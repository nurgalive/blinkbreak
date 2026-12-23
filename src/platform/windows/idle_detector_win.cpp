// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file idle_detector_win.cpp
/// @brief Windows-specific idle detection implementation.

#include "idle_detector_win.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

#include <spdlog/spdlog.h>

// Windows headers
#ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
  #define NOMINMAX
#endif
#include <windows.h>
#include <wtsapi32.h>

namespace blinkbreak::platform
{

using namespace std::chrono_literals;

namespace
{

std::optional<IdleDetectorWin::InputTicks> QueryInputTicks()
{
  LASTINPUTINFO info{};
  info.cbSize = sizeof(LASTINPUTINFO);
  if (!GetLastInputInfo(&info))
  {
    spdlog::warn("GetLastInputInfo failed, error={}", GetLastError());
    return std::nullopt;
  }
  // Read after the last input, so it is never the earlier of the two.
  return IdleDetectorWin::InputTicks{.last_input = info.dwTime, .now = GetTickCount()};
}

/// Whether the session is locked. A disconnected session counts too: another user has signed in,
/// or the window of the remote desktop was closed. An unknown state counts as unlocked.
bool QuerySessionLocked()
{
  LPWSTR buffer = nullptr;
  DWORD size = 0;
  if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx,
                                   &buffer, &size))
  {
    // Once, because this runs twice a second.
    static std::once_flag logged;
    std::call_once(logged, [error = GetLastError()]
                   { spdlog::warn("Cannot find out whether the PC is locked, error={}", error); });
    return false;
  }
  bool locked = false;
  const auto* const info = reinterpret_cast<const WTSINFOEXW*>(buffer);
  if (size >= sizeof(WTSINFOEXW) && info->Level == 1)
  {
    const WTSINFOEX_LEVEL1_W& session = info->Data.WTSInfoExLevel1;
    locked =
        session.SessionFlags == WTS_SESSIONSTATE_LOCK || session.SessionState == WTSDisconnected;
  }
  WTSFreeMemory(buffer);
  return locked;
}

}  // namespace

IdleDetectorWin::IdleDetectorWin(InputTicksQuery query, LockedQuery locked_query)
    : query_(std::move(query)),
      locked_query_(std::move(locked_query)),
      running_(false),
      is_idle_(false),
      threshold_(300s)
{  // Default 5 minutes
  spdlog::debug("IdleDetectorWin created with threshold={}s", threshold_.count());
}

IdleDetectorWin::~IdleDetectorWin()
{
  IdleDetectorWin::Stop();
  spdlog::debug("IdleDetectorWin destroyed");
}

void IdleDetectorWin::Start()
{
  if (running_.load())
  {
    spdlog::warn("IdleDetectorWin::Start called but already running");
    return;
  }

  spdlog::info("IdleDetectorWin starting monitoring");
  running_.store(true);
  is_idle_.store(false);
  {
    std::lock_guard lock(mutex_);
    locked_since_.reset();
    back_at_.reset();
    last_poll_.reset();
  }
  monitor_thread_ = std::thread(&IdleDetectorWin::MonitorThreadFunc, this);
}

void IdleDetectorWin::Stop()
{
  if (!running_.load())
  {
    return;
  }

  spdlog::info("IdleDetectorWin stopping monitoring");
  running_.store(false);

  if (monitor_thread_.joinable())
  {
    monitor_thread_.join();
  }

  std::lock_guard lock(mutex_);
  locked_since_.reset();
}

bool IdleDetectorWin::IsRunning() const
{
  return running_.load();
}

std::optional<IdleDetectorWin::InputTicks> IdleDetectorWin::ReadInputTicks() const
{
  return query_ ? query_() : QueryInputTicks();
}

std::chrono::milliseconds IdleDetectorWin::GetIdleTime() const
{
  // Reads the ticks under the lock, so that they are not older than the ones TrackLock() stored.
  std::lock_guard lock(mutex_);
  const auto ticks = ReadInputTicks();
  if (!ticks)
  {
    return std::chrono::milliseconds(0);
  }

  // Unsigned, so the difference is right even when the tick count started again in between.
  std::uint32_t idle_ticks = ticks->now - ticks->last_input;
  if (locked_since_)
  {
    // Moving the mouse on the lock screen is not coming back.
    idle_ticks = std::max(idle_ticks, ticks->now - *locked_since_);
  }
  else if (user_present_)
  {
    idle_ticks = 0;
  }
  else if (back_at_)
  {
    // Unlocking is coming back, also with a camera, which needs no input.
    idle_ticks = std::min(idle_ticks, ticks->now - *back_at_);
  }
  return std::chrono::milliseconds(idle_ticks);
}

std::chrono::milliseconds IdleDetectorWin::GetLockedTime()
{
  // Far more than the time between two polls, so the monitoring thread has not run: the PC slept.
  constexpr std::uint32_t kStaleTicks = 5'000;

  std::lock_guard lock(mutex_);
  const auto ticks = running_.load() ? ReadInputTicks() : std::nullopt;
  if (!ticks)
  {
    return std::chrono::milliseconds(0);
  }
  if (last_poll_ && ticks->now - *last_poll_ >= kStaleTicks)
  {
    TrackLock();
  }
  return std::chrono::milliseconds(locked_since_ ? ticks->now - *locked_since_ : 0);
}

void IdleDetectorWin::SetUserPresent(bool present)
{
  std::lock_guard lock(mutex_);
  if (user_present_ == present)
  {
    return;
  }
  user_present_ = present;
  if (const auto ticks = present ? std::nullopt : ReadInputTicks())
  {
    back_at_ = ticks->now;
  }
}

bool IdleDetectorWin::TrackLock()
{
  const bool locked = locked_query_ ? locked_query_() : QuerySessionLocked();
  const auto ticks = ReadInputTicks();
  if (!ticks)
  {
    return locked;
  }
  if (locked && !locked_since_)
  {
    // The PC can have slept since the last poll, and then it was locked before that.
    locked_since_ = last_poll_.value_or(ticks->now);
    back_at_.reset();
  }
  else if (!locked && locked_since_)
  {
    locked_since_.reset();
    back_at_ = ticks->now;
  }
  else if (back_at_ && ticks->now - ticks->last_input < ticks->now - *back_at_)
  {
    back_at_.reset();
  }
  last_poll_ = ticks->now;
  return locked;
}

bool IdleDetectorWin::IsIdle() const
{
  return is_idle_.load();
}

void IdleDetectorWin::SetIdleThreshold(std::chrono::seconds threshold)
{
  std::lock_guard lock(mutex_);
  threshold_ = threshold;
  spdlog::debug("IdleDetectorWin threshold set to {}s", threshold.count());
}

std::chrono::seconds IdleDetectorWin::GetIdleThreshold() const
{
  std::lock_guard lock(mutex_);
  return threshold_;
}

void IdleDetectorWin::SetOnIdle(std::function<void()> callback)
{
  std::lock_guard lock(mutex_);
  on_idle_ = std::move(callback);
}

void IdleDetectorWin::SetOnActive(std::function<void()> callback)
{
  std::lock_guard lock(mutex_);
  on_active_ = std::move(callback);
}

void IdleDetectorWin::MonitorThreadFunc()
{
  spdlog::debug("Idle monitor thread started");

  constexpr auto kPollInterval = 500ms;

  while (running_.load())
  {
    bool locked = false;
    {
      std::lock_guard lock(mutex_);
      locked = TrackLock();
    }
    const auto idle_time = GetIdleTime();
    std::chrono::seconds threshold;
    std::function<void()> on_idle;
    std::function<void()> on_active;

    {
      std::lock_guard lock(mutex_);
      threshold = threshold_;
      on_idle = on_idle_;
      on_active = on_active_;
    }

    const bool was_idle = is_idle_.load();
    const bool now_idle = locked || idle_time >= threshold;

    if (now_idle && !was_idle)
    {
      // Transition to idle
      spdlog::info("User became idle ({}idle for {}s, threshold={}s)", locked ? "PC locked, " : "",
                   std::chrono::duration_cast<std::chrono::seconds>(idle_time).count(),
                   threshold.count());
      is_idle_.store(true);
      if (on_idle)
      {
        on_idle();
      }
    }
    else if (!now_idle && was_idle)
    {
      // Transition to active
      spdlog::info("User became active");
      is_idle_.store(false);
      if (on_active)
      {
        on_active();
      }
    }

    std::this_thread::sleep_for(kPollInterval);
  }

  spdlog::debug("Idle monitor thread stopped");
}

// Factory function implementation
std::unique_ptr<IIdleDetector> CreateIdleDetector()
{
  return std::make_unique<IdleDetectorWin>();
}

}  // namespace blinkbreak::platform
