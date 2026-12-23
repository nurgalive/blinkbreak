// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file call_detector_win.hpp
/// @brief Finds out from Windows' own record whether an app uses the microphone or camera.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief Finds an app that is using a device, in the record that Windows keeps of each use.
/// @param store_path The record of one device, a key under HKEY_CURRENT_USER.
/// @param boot_time When Windows started, as a FILETIME value. A use that began before that and
///        has no end was cut off with the power.
/// @return The name of the app, or nullopt if no app uses the device.
[[nodiscard]] std::optional<std::string> FindDeviceUser(const std::wstring& store_path,
                                                        std::uint64_t boot_time);

/// @brief Windows implementation of ICallDetector.
///
/// Windows shows the user which apps have used the microphone and camera, and when. A thread polls
/// that record. Only the user's own list counts: the one for the whole PC has the camera in use
/// whenever Windows Hello recognizes a face.
class CallDetectorWin : public ICallDetector
{
public:
  /// @brief Names an app that uses the microphone or camera now. Runs on the poll thread.
  using DeviceUserQuery = std::function<std::optional<std::string>()>;

  /// @brief Constructs the detector.
  /// @param query Replaces the OS query, for tests; empty queries the OS.
  /// @param interval The time between two polls.
  explicit CallDetectorWin(DeviceUserQuery query = {},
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

private:
  /// @brief Stops monitoring; also for the destructor, which must not call a virtual function.
  void StopThread();

  /// @brief Polls until Stop().
  void PollThread();

  const DeviceUserQuery query_;  ///< Replaces the OS query, unless empty.
  const std::chrono::milliseconds interval_;
  std::atomic<bool> in_call_{false};
  std::atomic<bool> running_{false};
  std::mutex mutex_;                 ///< Guards the wait between two polls.
  std::condition_variable stopped_;  ///< Notified by Stop().
  std::thread poll_thread_;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_CALL_DETECTOR_WIN_HPP
