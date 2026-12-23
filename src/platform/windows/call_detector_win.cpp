// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file call_detector_win.cpp
/// @brief Reads which apps use the microphone and camera from the CapabilityAccessManager record.

#include "call_detector_win.hpp"

#include <array>
#include <filesystem>
#include <memory>
#include <type_traits>
#include <utility>

#include <spdlog/spdlog.h>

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
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\";

/// Desktop apps are one level further down than apps from the Store.
constexpr const wchar_t* kDesktopApps = L"\\NonPackaged";

struct KeyCloser
{
  void operator()(HKEY key) const { RegCloseKey(key); }
};
using UniqueKey = std::unique_ptr<std::remove_pointer_t<HKEY>, KeyCloser>;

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

/// Looks through the apps in one key.
std::optional<std::string> FindAppUsingDevice(const std::wstring& path, std::uint64_t boot_time)
{
  HKEY opened = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &opened) != ERROR_SUCCESS)
  {
    return std::nullopt;
  }
  const UniqueKey key(opened);

  std::array<wchar_t, 256> name{};  // A key name has at most 255 characters.
  for (DWORD index = 0;; ++index)
  {
    auto length = static_cast<DWORD>(name.size());
    if (RegEnumKeyExW(key.get(), index, name.data(), &length, nullptr, nullptr, nullptr, nullptr) !=
        ERROR_SUCCESS)
    {
      return std::nullopt;
    }
    // The end is zero until the app stops using the device, also when the app crashes.
    const auto start = ReadTime(key.get(), name.data(), L"LastUsedTimeStart");
    const auto stop = ReadTime(key.get(), name.data(), L"LastUsedTimeStop");
    if (start && stop && *stop == 0 && *start >= boot_time)
    {
      return AppName(name.data());
    }
  }
}

std::uint64_t BootTime()
{
  constexpr std::uint64_t kFileTimePerMillisecond = 10'000;
  FILETIME now{};
  GetSystemTimeAsFileTime(&now);
  const std::uint64_t ticks =
      (static_cast<std::uint64_t>(now.dwHighDateTime) << 32U) | now.dwLowDateTime;
  return ticks - (GetTickCount64() * kFileTimePerMillisecond);
}

std::optional<std::string> QueryDeviceUser()
{
  const std::uint64_t boot_time = BootTime();
  for (const wchar_t* device : {L"microphone", L"webcam"})
  {
    if (auto app = FindDeviceUser(std::wstring(kStore) + device, boot_time))
    {
      return app;
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<std::string> FindDeviceUser(const std::wstring& store_path, std::uint64_t boot_time)
{
  if (auto store_app = FindAppUsingDevice(store_path, boot_time))
  {
    return store_app;
  }
  return FindAppUsingDevice(store_path + kDesktopApps, boot_time);
}

CallDetectorWin::CallDetectorWin(DeviceUserQuery query, std::chrono::milliseconds interval)
    : query_(std::move(query)), interval_(interval)
{
}

CallDetectorWin::~CallDetectorWin()
{
  StopThread();
}

void CallDetectorWin::Start()
{
  if (running_.exchange(true))
  {
    return;
  }
  poll_thread_ = std::thread(&CallDetectorWin::PollThread, this);
}

void CallDetectorWin::Stop()
{
  StopThread();
}

void CallDetectorWin::StopThread()
{
  {
    std::lock_guard lock(mutex_);
    running_.store(false);
  }
  stopped_.notify_all();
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

void CallDetectorWin::PollThread()
{
  std::unique_lock lock(mutex_);
  while (running_.load())
  {
    lock.unlock();
    const auto app = query_ ? query_() : QueryDeviceUser();
    if (app.has_value() != in_call_.load())
    {
      if (app)
      {
        spdlog::info("Call started: {} uses the microphone or camera", *app);
      }
      else
      {
        spdlog::info("Call ended: no app uses the microphone or camera");
      }
      in_call_.store(app.has_value());
    }
    lock.lock();
    stopped_.wait_for(lock, interval_, [this] { return !running_.load(); });
  }
}

std::unique_ptr<ICallDetector> CreateCallDetector()
{
  return std::make_unique<CallDetectorWin>();
}

}  // namespace blinkbreak::platform
