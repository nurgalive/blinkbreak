// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file idle_detector_win.hpp
/// @brief Windows-specific idle detection implementation.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_IDLE_DETECTOR_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_IDLE_DETECTOR_WIN_HPP

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief Windows implementation of idle detection using GetLastInputInfo.
///
/// This implementation polls the system at regular intervals to check the
/// time since last user input. When the idle time exceeds the configured
/// threshold, the on_idle callback is invoked. When user activity resumes,
/// the on_active callback is invoked.
///
/// A user who locks the PC is idle at once, and active again when it is unlocked.
class IdleDetectorWin : public IIdleDetector
{
public:
  /// @brief Two readings of the Windows tick count: milliseconds since the system started, which
  /// begin again at zero after 49.7 days.
  struct InputTicks
  {
    std::uint32_t last_input = 0;  ///< When the user last pressed a key or used the mouse.
    std::uint32_t now = 0;         ///< The tick count now.
  };

  /// @brief Reads the ticks, or returns std::nullopt if Windows does not give them. Runs on the
  /// monitoring thread and on every thread that calls GetIdleTime().
  using InputTicksQuery = std::function<std::optional<InputTicks>()>;

  /// @brief Tells whether the PC is locked. Runs on the monitoring thread, and after a sleep on the
  /// thread that calls GetLockedTime(), while mutex_ is held.
  using LockedQuery = std::function<bool()>;

  /// @brief Constructs the idle detector.
  /// @param query Replaces the OS query for the last input, for tests; empty queries the OS.
  /// @param locked_query Replaces the OS query for the lock, for tests; empty queries the OS.
  explicit IdleDetectorWin(InputTicksQuery query = {}, LockedQuery locked_query = {});

  /// @brief Destructor - stops monitoring thread.
  ~IdleDetectorWin() override;

  // Non-copyable, non-movable
  IdleDetectorWin(const IdleDetectorWin&) = delete;
  IdleDetectorWin& operator=(const IdleDetectorWin&) = delete;
  IdleDetectorWin(IdleDetectorWin&&) = delete;
  IdleDetectorWin& operator=(IdleDetectorWin&&) = delete;

  /// @brief Starts monitoring for idle state.
  void Start() override;

  /// @brief Stops monitoring.
  void Stop() override;

  /// @brief Checks if the detector is currently monitoring.
  /// @return True if monitoring is active.
  [[nodiscard]] bool IsRunning() const override;

  /// @brief Gets current idle time in milliseconds.
  /// @return The duration since last user input, or since the PC was locked if that is longer.
  [[nodiscard]] std::chrono::milliseconds GetIdleTime() const override;

  /// @brief Gets how long the PC has been locked.
  /// @return The duration, or zero while the PC is not locked or monitoring is not active. Right
  /// after the PC slept, this is already up to date.
  [[nodiscard]] std::chrono::milliseconds GetLockedTime() override;

  /// @brief Tells the detector that the user is there, even without any input, as in a call.
  /// @param present Whether the user is known to be there.
  void SetUserPresent(bool present) override;

  /// @brief Checks if the user is currently considered idle.
  /// @return True if idle time exceeds the configured threshold or the PC is locked.
  [[nodiscard]] bool IsIdle() const override;

  /// @brief Sets the idle threshold duration.
  /// @param threshold Duration of inactivity before user is considered idle.
  void SetIdleThreshold(std::chrono::seconds threshold) override;

  /// @brief Gets the current idle threshold.
  /// @return The configured idle threshold.
  [[nodiscard]] std::chrono::seconds GetIdleThreshold() const override;

  /// @brief Sets callback for when user becomes idle.
  /// @param callback Function called when user transitions to idle state.
  void SetOnIdle(std::function<void()> callback) override;

  /// @brief Sets callback for when user becomes active.
  /// @param callback Function called when user transitions to active state.
  void SetOnActive(std::function<void()> callback) override;

private:
  /// @brief Monitoring thread function.
  void MonitorThreadFunc();

  /// @brief Reads the ticks from the query or from the OS.
  [[nodiscard]] std::optional<InputTicks> ReadInputTicks() const;

  /// @brief Remembers since when the PC is locked, or when it was unlocked. Hold mutex_.
  /// @return Whether it is locked.
  bool TrackLock();

  const InputTicksQuery query_;      ///< Replaces the OS query, unless empty.
  const LockedQuery locked_query_;   ///< Replaces the OS query, unless empty.
  std::thread monitor_thread_;       ///< Background monitoring thread.
  std::atomic<bool> running_;        ///< Whether monitoring is active.
  std::atomic<bool> is_idle_;        ///< Current idle state.
  mutable std::mutex mutex_;         ///< Protects callbacks and threshold.
  std::chrono::seconds threshold_;   ///< Idle threshold duration.
  std::function<void()> on_idle_;    ///< Callback when user becomes idle.
  std::function<void()> on_active_;  ///< Callback when user becomes active.

  // Ticks, guarded by mutex_.
  std::optional<std::uint32_t> locked_since_;  ///< Set while the PC is locked.
  /// Set from unlocking, or from the end of SetUserPresent(), until the next input.
  std::optional<std::uint32_t> back_at_;
  bool user_present_ = false;               ///< See SetUserPresent().
  std::optional<std::uint32_t> last_poll_;  ///< When TrackLock() last looked.
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_IDLE_DETECTOR_WIN_HPP
