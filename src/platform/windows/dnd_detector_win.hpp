// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file dnd_detector_win.hpp
/// @brief Windows Do Not Disturb detection.

#ifndef BLINKBREAK_PLATFORM_DND_DETECTOR_WIN_HPP
#define BLINKBREAK_PLATFORM_DND_DETECTOR_WIN_HPP

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief Extracts the `selectedProfile` value from `readCloudDataSettings.exe` output.
/// @param output Standard output of the Quiet Hours settings query.
/// @return The profile name, or std::nullopt if the output does not contain one.
[[nodiscard]] std::optional<std::string> ParseQuietHoursSelectedProfile(std::string_view output);

/// @brief Reports whether a Quiet Hours profile holds back notifications.
/// @param profile A `selectedProfile` value such as `Microsoft.QuietHoursProfile.PriorityOnly`.
/// @return True for any non-empty profile other than the `Unrestricted` one.
[[nodiscard]] bool IsQuietHoursProfileRestricted(std::string_view profile);

/// @brief Decides when the poll thread runs the Quiet Hours probe.
///
/// The probe starts `readCloudDataSettings.exe`, which takes 50-150 ms, so it runs only when
/// the registry values that store the setting change. The poll thread reads them every poll
/// and passes them in as one blob. If they cannot be read, the probe runs at a fixed interval
/// instead. Unchanged values are still probed again now and then, in case Windows keeps the
/// setting somewhere else as well.
class QuietHoursProbeSchedule
{
public:
  using Clock = std::chrono::steady_clock;  ///< The clock of the intervals.
  using Blob = std::vector<std::uint8_t>;   ///< The registry values, joined.

  /// @brief Probe interval while the registry values cannot be read.
  static constexpr std::chrono::seconds kUnreadableInterval{10};

  /// @brief Probe interval while the registry values stay the same.
  static constexpr std::chrono::seconds kUnchangedInterval{60};

  /// @brief Reports whether the probe should run now.
  /// @param blob The registry values now, or std::nullopt if they cannot be read.
  /// @param now The current time.
  [[nodiscard]] bool IsDue(const std::optional<Blob>& blob, Clock::time_point now) const;

  /// @brief Records a probe, successful or not.
  /// @param blob The registry values read before the probe, or std::nullopt.
  /// @param now The time of the probe.
  void RecordProbe(std::optional<Blob> blob, Clock::time_point now);

private:
  std::optional<Clock::time_point> last_probe_;
  std::optional<Blob> last_blob_;
};

/// @brief Windows implementation of IDndDetector.
///
/// A background thread polls the Windows 11 Focus session (WinRT), the Windows 11 Quiet Hours
/// profile (`readCloudDataSettings.exe`) and SHQueryUserNotificationState, in that order. Only
/// that thread queries the OS; every public method reads the cached result and returns at once.
class DndDetectorWin : public IDndDetector
{
public:
  /// @brief Returns the current state. Runs on the poll thread.
  using StateQuery = std::function<DndState()>;

  /// @brief Constructs the detector.
  /// @param query Replaces the OS queries, for tests; empty queries the OS. With a replacement
  ///        the poll thread neither joins a COM apartment nor starts the Quiet Hours probe.
  explicit DndDetectorWin(StateQuery query = {});
  ~DndDetectorWin() override;

  // Non-copyable, non-movable
  DndDetectorWin(const DndDetectorWin&) = delete;
  DndDetectorWin& operator=(const DndDetectorWin&) = delete;
  DndDetectorWin(DndDetectorWin&&) = delete;
  DndDetectorWin& operator=(DndDetectorWin&&) = delete;

  void Start() override;
  void Stop() override;
  [[nodiscard]] bool IsRunning() const override;
  [[nodiscard]] DndState GetState() const override;
  [[nodiscard]] bool IsDndActive() const override;
  [[nodiscard]] bool IsFullScreenDetected() const override;
  void SetOnDndChange(std::function<void(bool)> callback) override;
  void SetPollingInterval(std::chrono::milliseconds interval) override;
  [[nodiscard]] std::chrono::milliseconds GetPollingInterval() const override;

private:
  /// @brief Closes a Win32 HANDLE; keeps <Windows.h> out of this header.
  struct HandleCloser
  {
    void operator()(void* handle) const;
  };
  using UniqueHandle = std::unique_ptr<void, HandleCloser>;

  /// @brief Background thread function for polling DND state.
  void PollThread();

  /// @brief Queries the current DND state from the OS. Poll thread only.
  /// @return The current DndState.
  [[nodiscard]] DndState QueryState();

  /// @brief Checks if Windows 11 Focus mode is active.
  ///
  /// This prefers the documented FocusSessionManager API and only falls back
  /// to the registry heuristic when the runtime API is unavailable.
  /// @return True if Focus mode is active.
  [[nodiscard]] bool IsWindows11FocusActive() const;

  /// @brief Queries the Windows 11 FocusSessionManager API. Needs COM on the calling thread.
  /// @param is_active Receives the current Focus active flag.
  /// @return True if the API was available and queried successfully.
  [[nodiscard]] bool TryGetWindows11FocusActive(bool& is_active) const;

  /// @brief Fallback registry heuristic for Windows 11 Focus mode.
  /// @return True if the legacy registry heuristic indicates Focus activity.
  [[nodiscard]] bool IsWindows11FocusActiveViaRegistry() const;

  /// @brief Checks if Windows 11 Do Not Disturb is active. Poll thread only.
  ///
  /// Runs the Quiet Hours probe when quiet_hours_schedule_ says so and otherwise returns the
  /// last result.
  /// @return True if a non-Unrestricted Quiet Hours profile is selected.
  [[nodiscard]] bool IsWindows11DoNotDisturbActive();

  /// @brief Runs `readCloudDataSettings.exe` from the system directory. Poll thread only.
  /// @return Its standard output, or std::nullopt if it could not start, failed, timed out or
  ///         was cancelled by Stop().
  [[nodiscard]] std::optional<std::string> RunQuietHoursProbe();

  /// @brief Converts a DndState into the corresponding shell API reason string.
  /// @param state The state to describe.
  /// @return Human-readable reason string.
  [[nodiscard]] static const char* QueryReasonToString(DndState state);

  std::atomic<bool> running_{false};
  std::atomic<DndState> current_state_{DndState::AcceptsNotifications};
  std::atomic<bool> last_dnd_active_{false};
  /// Asking for Focus takes 3 ms, most of it in another process, so no more often than needed.
  std::atomic<std::chrono::milliseconds> polling_interval_{std::chrono::milliseconds{2000}};
  std::function<void(bool)> on_dnd_change_;
  StateQuery state_query_;  ///< Empty: QueryState(). Read only by the poll thread.
  std::thread poll_thread_;
  /// Manual-reset event set by Stop(); wakes the poll thread and cancels a running probe.
  UniqueHandle stop_event_;
  mutable std::mutex mutex_;

  // Used only by the poll thread; reset by Start() before the thread starts.
  QuietHoursProbeSchedule quiet_hours_schedule_;
  bool quiet_hours_restricted_ = false;
  bool quiet_hours_probe_available_ = true;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_DND_DETECTOR_WIN_HPP
