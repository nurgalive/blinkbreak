// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file call_detector_win.hpp
/// @brief Finds out from Windows' own record which apps use the microphone or camera.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief The times that decide which uses count, as FILETIME values.
struct DeviceUseTimes
{
  /// When Windows started. A use that began before that and has no end was cut off with the power.
  std::uint64_t boot = 0;
  /// Apps that began their latest use before this are left out.
  std::uint64_t oldest = 0;
};

/// @brief Reads the apps from the record that Windows keeps of each use of a device.
/// @param stores The records of the devices, keys under HKEY_CURRENT_USER.
/// @param times Which uses count.
/// @return Each app once, even if it is in several records or was started from several folders.
[[nodiscard]] std::vector<DeviceApp> ReadDeviceApps(const std::vector<std::wstring>& stores,
                                                    const DeviceUseTimes& times);

/// @brief Lets Windows report when anything in a registry key changes, also in the keys below it.
class RegistryWatcher
{
public:
  /// @param key The key under HKEY_CURRENT_USER. It does not have to exist yet.
  explicit RegistryWatcher(std::wstring key);
  ~RegistryWatcher();

  // Non-copyable, non-movable
  RegistryWatcher(const RegistryWatcher&) = delete;
  RegistryWatcher& operator=(const RegistryWatcher&) = delete;
  RegistryWatcher(RegistryWatcher&&) = delete;
  RegistryWatcher& operator=(RegistryWatcher&&) = delete;

  /// @brief Asks for the next change. Call it before reading the key, so that a change in between
  /// is reported too.
  /// @return False if Windows cannot report changes, for example because there is no such key.
  [[nodiscard]] bool Arm();

  /// @brief The event (a HANDLE) that is set from the change until the next Arm().
  [[nodiscard]] void* Event() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// @brief Windows implementation of ICallDetector.
///
/// Windows shows the user which apps have used the microphone and camera, and when. A thread reads
/// that record whenever it changes. Only the user's own list counts: the one for the whole PC has
/// the camera in use whenever Windows Hello recognizes a face.
class CallDetectorWin : public ICallDetector
{
public:
  /// @brief Finds the apps that use the microphone or camera, or did lately. Runs on the poll
  /// thread.
  using DeviceAppsQuery = std::function<std::vector<DeviceApp>()>;

  /// @brief Constructs the detector.
  /// @param query Replaces the OS query, for tests; empty queries the OS.
  /// @param interval The shortest time between two polls, and from a change to the poll for it.
  /// @param record The key that Windows watches for a @p query of a test. Without one, the thread
  /// polls after each interval.
  explicit CallDetectorWin(DeviceAppsQuery query = {},
                           std::chrono::milliseconds interval = std::chrono::seconds(2),
                           std::wstring record = {});
  ~CallDetectorWin() override;

  // Non-copyable, non-movable
  CallDetectorWin(const CallDetectorWin&) = delete;
  CallDetectorWin& operator=(const CallDetectorWin&) = delete;
  CallDetectorWin(CallDetectorWin&&) = delete;
  CallDetectorWin& operator=(CallDetectorWin&&) = delete;

  void Start() override;
  void Stop() override;
  [[nodiscard]] bool IsRunning() const override;
  [[nodiscard]] bool IsInCall() const override;
  void SetIgnoredApps(std::vector<std::string> ids) override;
  [[nodiscard]] std::vector<DeviceApp> GetApps() const override;

private:
  /// @brief Stops monitoring; also for the destructor, which must not call a virtual function.
  void StopThread();

  /// @brief Polls until Stop().
  void PollThread();

  /// @brief Waits until Stop(), or until @p changed (a HANDLE, may be null) is set or the time is
  /// over.
  /// @return True after Stop().
  [[nodiscard]] bool WaitForStop(std::chrono::milliseconds timeout, void* changed = nullptr) const;

  /// @brief Works out from the apps whether there is a call. Call it with mutex_ held.
  void UpdateCallLocked();

  const DeviceAppsQuery query_;  ///< Replaces the OS query, unless empty.
  const std::chrono::milliseconds interval_;
  const std::wstring record_;  ///< The key that Windows watches; empty if there is none.
  std::atomic<bool> in_call_{false};
  std::atomic<bool> running_{false};
  mutable std::mutex mutex_;  ///< Guards the lists.
  /// Manual-reset event (a HANDLE) set by Stop().
  std::unique_ptr<void, void (*)(void*)> stop_event_;
  std::vector<DeviceApp> apps_;  ///< What the latest poll found.
  std::vector<std::string> ignored_apps_;
  std::thread poll_thread_;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP
