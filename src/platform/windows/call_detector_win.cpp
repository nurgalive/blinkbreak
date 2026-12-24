// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file call_detector_win.cpp
/// @brief Reads which apps use the microphone and camera from the CapabilityAccessManager record.

#include "call_detector_win.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

#include <spdlog/spdlog.h>

#include "blinkbreak/app_id.hpp"
#include "blinkbreak/path_text.hpp"

// Windows headers
#ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
  #define NOMINMAX
#endif
#include <windows.h>

namespace blinkbreak::platform
{
namespace
{

constexpr const wchar_t* kStore =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore";

/// Desktop apps are one level further down than apps from the Store.
constexpr const wchar_t* kDesktopApps = L"\\NonPackaged";

/// How long an app stays in the list that the user can choose from.
constexpr std::chrono::days kAppListAge{30};

/// The longest time without a poll, in case Windows ever fails to report a change.
constexpr std::chrono::seconds kLongestWait{30};

struct KeyCloser
{
  void operator()(HKEY key) const { RegCloseKey(key); }
};
using UniqueKey = std::unique_ptr<std::remove_pointer_t<HKEY>, KeyCloser>;

void CloseEvent(void* event)
{
  CloseHandle(event);
}

std::optional<std::uint64_t> ReadTime(HKEY key, const wchar_t* app, const wchar_t* value)
{
  std::uint64_t time = 0;
  DWORD size = sizeof(time);
  if (RegGetValueW(key, app, value, RRF_RT_REG_QWORD, nullptr, &time, &size) != ERROR_SUCCESS)
  {
    return std::nullopt;
  }
  return time;
}

/// The key of a desktop app is its path, with '#' for each backslash.
std::string AppName(const std::wstring& key_name)
{
  return PathToUtf8(std::filesystem::path(key_name.substr(key_name.rfind(L'#') + 1)));
}

/// Adds the apps in one key to @p apps.
void ReadKey(const std::wstring& path, const DeviceUseTimes& times, std::vector<DeviceApp>& apps)
{
  HKEY opened = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &opened) != ERROR_SUCCESS)
  {
    return;
  }
  const UniqueKey key(opened);

  std::array<wchar_t, 256> name{};  // A key name has at most 255 characters.
  for (DWORD index = 0;; ++index)
  {
    auto length = static_cast<DWORD>(name.size());
    if (RegEnumKeyExW(key.get(), index, name.data(), &length, nullptr, nullptr, nullptr, nullptr) !=
        ERROR_SUCCESS)
    {
      return;
    }
    const auto start = ReadTime(key.get(), name.data(), L"LastUsedTimeStart");
    const auto stop = ReadTime(key.get(), name.data(), L"LastUsedTimeStop");
    if (!start || !stop)
    {
      continue;
    }
    // The end is zero until the app stops using the device, also when the app crashes.
    const bool in_use = *stop == 0 && *start >= times.boot;
    if (!in_use && *start < times.oldest)
    {
      continue;
    }
    DeviceApp app{.id = AppName(name.data()), .in_use = in_use};
    const auto known = std::ranges::find_if(
        apps, [&](const DeviceApp& other) { return IsSameApp(other.id, app.id); });
    if (known == apps.end())
    {
      apps.push_back(std::move(app));
    }
    else
    {
      known->in_use = known->in_use || in_use;
    }
  }
}

DeviceUseTimes UseTimes()
{
  constexpr std::uint64_t kFileTimePerMillisecond = 10'000;
  FILETIME file_time{};
  GetSystemTimeAsFileTime(&file_time);
  const std::uint64_t now =
      (static_cast<std::uint64_t>(file_time.dwHighDateTime) << 32U) | file_time.dwLowDateTime;
  const std::chrono::milliseconds list_age = kAppListAge;
  return {.boot = now - (GetTickCount64() * kFileTimePerMillisecond),
          .oldest = now - (static_cast<std::uint64_t>(list_age.count()) * kFileTimePerMillisecond)};
}

std::vector<DeviceApp> QueryDeviceApps()
{
  return ReadDeviceApps(
      {std::wstring(kStore) + L"\\microphone", std::wstring(kStore) + L"\\webcam"}, UseTimes());
}

}  // namespace

std::vector<DeviceApp> ReadDeviceApps(const std::vector<std::wstring>& stores,
                                      const DeviceUseTimes& times)
{
  std::vector<DeviceApp> apps;
  for (const std::wstring& store : stores)
  {
    ReadKey(store, times, apps);
    ReadKey(store + kDesktopApps, times, apps);
  }
  return apps;
}

struct RegistryWatcher::Impl
{
  std::wstring path;
  std::unique_ptr<void, void (*)(void*)> event{CreateEventW(nullptr, TRUE, FALSE, nullptr),
                                               &CloseEvent};
  UniqueKey key;  ///< Declared after the event, because closing the key sets it.
  bool armed = false;
};

RegistryWatcher::RegistryWatcher(std::wstring key) : impl_(std::make_unique<Impl>())
{
  impl_->path = std::move(key);
}

RegistryWatcher::~RegistryWatcher() = default;

bool RegistryWatcher::Arm()
{
  if (!impl_->event)
  {
    return false;
  }
  // Windows takes each request in addition to the ones before it, so ask only once for each change.
  if (impl_->armed && WaitForSingleObject(impl_->event.get(), 0) == WAIT_TIMEOUT)
  {
    return true;
  }
  impl_->armed = false;
  if (!impl_->key)
  {
    HKEY opened = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, impl_->path.c_str(), 0, KEY_NOTIFY, &opened) !=
        ERROR_SUCCESS)
    {
      return false;
    }
    impl_->key.reset(opened);
  }
  ResetEvent(impl_->event.get());
  constexpr DWORD kChanges =
      REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC;
  if (RegNotifyChangeKeyValue(impl_->key.get(), TRUE, kChanges, impl_->event.get(), TRUE) !=
      ERROR_SUCCESS)
  {
    impl_->key.reset();  // The key was deleted. Another one can take its place.
    return false;
  }
  impl_->armed = true;
  return true;
}

void* RegistryWatcher::Event() const
{
  return impl_->event.get();
}

CallDetectorWin::CallDetectorWin(DeviceAppsQuery query, std::chrono::milliseconds interval,
                                 std::wstring record)
    : query_(std::move(query)),
      interval_(interval),
      record_(query_ ? std::move(record) : std::wstring(kStore)),
      stop_event_(CreateEventW(nullptr, TRUE, FALSE, nullptr), &CloseEvent)
{
}

CallDetectorWin::~CallDetectorWin()
{
  StopThread();
}

void CallDetectorWin::Start()
{
  if (!stop_event_)
  {
    spdlog::error("CallDetectorWin: cannot start without a stop event");
    return;
  }
  if (running_.exchange(true))
  {
    return;
  }
  ResetEvent(stop_event_.get());
  poll_thread_ = std::thread(&CallDetectorWin::PollThread, this);
}

void CallDetectorWin::Stop()
{
  StopThread();
}

void CallDetectorWin::StopThread()
{
  {
    // So that SetIgnoredApps() cannot start a call after this.
    std::lock_guard lock(mutex_);
    running_.store(false);
  }
  if (stop_event_)
  {
    SetEvent(stop_event_.get());
  }
  if (poll_thread_.joinable())
  {
    poll_thread_.join();
  }
  in_call_.store(false);
}

bool CallDetectorWin::IsRunning() const
{
  return running_.load();
}

bool CallDetectorWin::IsInCall() const
{
  return in_call_.load();
}

void CallDetectorWin::SetIgnoredApps(std::vector<std::string> ids)
{
  std::lock_guard lock(mutex_);
  ignored_apps_ = std::move(ids);
  if (running_.load())
  {
    UpdateCallLocked();
  }
}

std::vector<DeviceApp> CallDetectorWin::GetApps() const
{
  std::lock_guard lock(mutex_);
  return apps_;
}

void CallDetectorWin::UpdateCallLocked()
{
  const auto is_ignored = [this](const DeviceApp& app)
  {
    return std::ranges::any_of(ignored_apps_,
                               [&](const std::string& id) { return IsSameApp(id, app.id); });
  };
  const auto caller = std::ranges::find_if(
      apps_, [&](const DeviceApp& app) { return app.in_use && !is_ignored(app); });
  const bool in_call = caller != apps_.end();
  if (in_call == in_call_.load())
  {
    return;
  }

  if (in_call)
  {
    spdlog::info("Call started: {} uses the microphone or camera", caller->id);
  }
  else if (const auto user = std::ranges::find_if(apps_, &DeviceApp::in_use); user != apps_.end())
  {
    spdlog::info("Call ended: {} uses the microphone or camera, but is ignored", user->id);
  }
  else
  {
    spdlog::info("Call ended: no app uses the microphone or camera");
  }
  in_call_.store(in_call);
}

void CallDetectorWin::PollThread()
{
  std::optional<RegistryWatcher> watcher;
  if (!record_.empty())
  {
    watcher.emplace(record_);
  }

  bool stopped = false;
  while (!stopped)
  {
    const bool watched = watcher && watcher->Arm();
    auto apps = query_ ? query_() : QueryDeviceApps();
    {
      std::lock_guard lock(mutex_);
      apps_ = std::move(apps);
      UpdateCallLocked();
    }
    stopped = watched && WaitForStop(kLongestWait, watcher->Event());
    // Also after a change: an app that only tries the microphone for a moment is no call.
    stopped = stopped || WaitForStop(interval_);
  }
}

bool CallDetectorWin::WaitForStop(std::chrono::milliseconds timeout, void* changed) const
{
  const std::array<HANDLE, 2> events = {stop_event_.get(), changed};
  const DWORD count = changed != nullptr ? 2 : 1;
  const DWORD result =
      WaitForMultipleObjects(count, events.data(), FALSE, static_cast<DWORD>(timeout.count()));
  if (result == WAIT_FAILED)
  {
    spdlog::error("CallDetectorWin: waiting for the next poll failed: {}", GetLastError());
  }
  return result == WAIT_OBJECT_0 || result == WAIT_FAILED;
}

std::unique_ptr<ICallDetector> CreateCallDetector()
{
  return std::make_unique<CallDetectorWin>();
}

}  // namespace blinkbreak::platform
