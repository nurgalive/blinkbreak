// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file call_detector_win.hpp
/// @brief Finds out from Windows' own record which apps use the microphone or camera.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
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
/// @return Each app once, even if it is in several records or was started from several folders.
[[nodiscard]] std::vector<DeviceApp> ReadDeviceApps(const std::vector<std::wstring>& stores,
                                                    const DeviceUseTimes& times);

/// @brief Windows implementation of ICallDetector.
///
/// Windows shows the user which apps have used the microphone and camera, and when. A thread polls
/// that record. Only the user's own list counts: the one for the whole PC has the camera in use
/// whenever Windows Hello recognizes a face.
class CallDetectorWin : public ICallDetector
{
public:
  /// @brief Finds the apps that use the microphone or camera, or did lately. Runs on the poll
  /// thread.
  using DeviceAppsQuery = std::function<std::vector<DeviceApp>()>;

  /// @brief Constructs the detector.
  /// @param query Replaces the OS query, for tests; empty queries the OS.
  /// @param interval The time between two polls.
  explicit CallDetectorWin(DeviceAppsQuery query = {},
                           std::chrono::milliseconds interval = std::chrono::seconds(2));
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

  /// @brief Works out from the apps whether there is a call. Call it with mutex_ held.
  void UpdateCallLocked();

  const DeviceAppsQuery query_;  ///< Replaces the OS query, unless empty.
  const std::chrono::milliseconds interval_;
  std::atomic<bool> in_call_{false};
  std::atomic<bool> running_{false};
  mutable std::mutex mutex_;         ///< Guards the lists and the wait between two polls.
  std::condition_variable stopped_;  ///< Notified by Stop().
  std::vector<DeviceApp> apps_;      ///< What the latest poll found.
  std::vector<std::string> ignored_apps_;
  std::thread poll_thread_;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP
