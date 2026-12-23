// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_harness.hpp
/// @brief Drives the real AppController with mock platform services and simulated time.

#ifndef BLINKBREAK_TESTS_TEST_HARNESS_HPP
#define BLINKBREAK_TESTS_TEST_HARNESS_HPP

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include <blinkbreak/events.hpp>
#include <blinkbreak/types.hpp>

#include "core/config_types.hpp"
#include "mock_platform.hpp"
#include "ui/app_controller.hpp"

namespace blinkbreak::testing
{

/// @brief What happened since the harness was initialized or ResetStats() was called.
struct TestStats
{
  int short_breaks_triggered = 0;      ///< Short-break overlays shown.
  int long_breaks_triggered = 0;       ///< Long-break overlays shown.
  int breaks_skipped = 0;              ///< Breaks the controller counted as skipped.
  int breaks_snoozed = 0;              ///< Entries into the Snoozed state.
  int notifications_shown = 0;         ///< Toasts shown through the notification manager.
  int idle_pauses = 0;                 ///< Pauses because the user went idle.
  int dnd_suppressions = 0;            ///< Breaks suppressed by DND or a full-screen app.
  DurationMs total_break_time{0};      ///< Simulated time spent in the BreakActive state.
  DurationMs total_simulated_time{0};  ///< Total simulated time.
};

/// @brief Runs the real AppController without a timer thread, an OS or a screen.
///
/// The controller gets mock platform services, a config file in a temporary folder and
/// Slint's testing backend, so its windows stay off screen. AdvanceTime() calls
/// AppController::Tick() and then runs the tasks the controller posted to the event loop,
/// which is what the timer thread and the event loop do in the app.
///
/// @code
/// TestHarness harness;
/// harness.InitializeWithDefaults();
/// harness.AdvanceTime(std::chrono::minutes(20));
/// EXPECT_EQ(harness.GetCurrentState(), State::kBreakActive);
/// @endcode
class TestHarness
{
public:
  TestHarness();
  ~TestHarness();

  // Non-copyable, non-movable
  TestHarness(const TestHarness&) = delete;
  TestHarness& operator=(const TestHarness&) = delete;
  TestHarness(TestHarness&&) = delete;
  TestHarness& operator=(TestHarness&&) = delete;

  /// @brief Saves @p config, then creates, initializes and starts a new controller.
  /// @details Fails the test if the controller rejects the configuration.
  /// @param config The configuration to start with.
  /// @param before_start Called once the mocks exist and before the controller is created,
  ///        to set them up (for example a dual-monitor layout).
  void Initialize(const AppConfig& config, const std::function<void()>& before_start = {});

  /// @brief Writes @p text to the config file as it is, then starts a new controller with it.
  void InitializeFromConfigText(std::string_view text);

  /// @brief Initializes with DefaultTestConfig().
  void InitializeWithDefaults();

  /// @brief 20-minute short breaks (20 s), 60-minute long breaks (5 min), idle detection
  ///        with resets after 20 minutes, notifications with a 30 s warning, auto-start.
  [[nodiscard]] static AppConfig DefaultTestConfig();

  // --- Time Simulation ---

  /// @brief Advances simulated time in steps, ticking the controller after each one.
  /// @param duration Amount of time to advance.
  /// @param step_size Time per tick (the app ticks every 100 ms).
  void AdvanceTime(DurationMs duration, DurationMs step_size = DurationMs(100));

  /// @brief Advances to just past the next scheduled break.
  /// @return The time advanced.
  DurationMs AdvanceToNextEvent();

  /// @brief Puts the PC to sleep for @p duration: no ticks, then the first one after waking up.
  void SimulateSleep(DurationMs duration);

  /// @brief Gets the simulated time since Initialize().
  [[nodiscard]] DurationMs GetSimulatedTime() const { return simulated_time_; }

  // --- User Simulation ---

  /// @brief Reports @p idle_duration of user inactivity through the idle detector.
  void SimulateIdle(DurationMs idle_duration);

  /// @brief Reports a PC that has been locked for @p locked_duration through the idle detector.
  void SimulateLock(DurationMs locked_duration);

  /// @brief Reports user input through the idle detector, which also unlocks the PC.
  void SimulateActivity();

  /// @brief Clicks Skip on the break overlay, if it is shown and offers Skip.
  void SimulateSkip();

  /// @brief Clicks Snooze on the break overlay, if it is shown and offers Snooze.
  void SimulateSnooze();

  /// @brief Clicks the body of the pre-break toast.
  void SimulateNotificationClick();

  /// @brief Reports a toast action, as WinToast does from its own thread.
  void SimulateNotificationAction(platform::NotificationAction action);

  // --- System Simulation ---

  /// @brief Turns DND (presentation mode) on or off.
  void SetDndActive(bool active);

  /// @brief Starts or ends a call. The controller notices with the next tick.
  void SetInCall(bool in_call);

  /// @brief Sets the apps that use the microphone or camera, or did lately.
  void SetDeviceApps(std::vector<platform::DeviceApp> apps);

  /// @brief Sets the DND detector's state.
  void SetDndState(platform::DndState state);

  /// @brief Reports a full-screen Direct3D app, or none.
  void SetFullScreenActive(bool active);

  /// @brief Replaces the monitor configuration.
  void SimulateMonitorChange(std::vector<platform::MonitorInfo> monitors);

  // --- State Queries ---

  /// @brief Gets the controller's state.
  [[nodiscard]] State GetCurrentState() const;

  /// @brief Whether a break is active (its overlay is then shown).
  [[nodiscard]] bool IsBreakActive() const;

  /// @brief Whether the timers are paused.
  [[nodiscard]] bool IsPaused() const;

  /// @brief Whether the timers are paused because the user went idle.
  [[nodiscard]] bool IsPausedByIdle() const;

  /// @brief Whether the break overlay is shown.
  [[nodiscard]] bool IsOverlayVisible() const;

  /// @brief Gets the time until the next break.
  [[nodiscard]] std::optional<Duration> GetTimeUntilBreak() const;

  /// @brief Gets the type of the next break.
  [[nodiscard]] BreakType GetNextBreakType() const;

  /// @brief Gets the statistics.
  [[nodiscard]] TestStats GetStats() const;

  /// @brief Starts counting statistics from zero.
  void ResetStats();

  // --- Configuration ---

  /// @brief Applies a configuration through AppController::UpdateConfig().
  /// @details Fails the test if the controller rejects it.
  void UpdateConfig(const AppConfig& config);

  /// @brief Gets the controller's configuration.
  [[nodiscard]] AppConfig GetConfig() const;

  /// @brief Gets the config file the controller reads and writes.
  [[nodiscard]] const std::filesystem::path& GetConfigPath() const { return config_path_; }

  /// @brief Gets the usage history file, next to the config file.
  [[nodiscard]] std::filesystem::path GetStatisticsPath() const
  {
    return temp_dir_ / "statistics.json";
  }

  /// @brief Gets the file with the state that survives a restart, next to the config file.
  [[nodiscard]] std::filesystem::path GetSavedStatePath() const { return temp_dir_ / "state.json"; }

  // --- Calendar ---

  /// @brief The date the controller takes as today. Fixed, so that no test depends on midnight.
  static constexpr std::chrono::year_month_day kFirstDay{
      std::chrono::year{2026}, std::chrono::December, std::chrono::day{15}};

  /// @brief Moves the controller to another day. Takes effect at once.
  void SetToday(std::chrono::year_month_day date) { today_ = date; }

  /// @brief The local time at which every test starts.
  static constexpr std::chrono::minutes kStartTime = std::chrono::hours(14);

  /// @brief Sets the controller's wall clock to @p time_of_day on kFirstDay. It then moves on
  /// with AdvanceTime() and SimulateSleep().
  void SetTimeOfDay(std::chrono::minutes time_of_day);

  /// @brief Gets the controller's wall clock.
  [[nodiscard]] std::chrono::system_clock::time_point GetNow() const
  {
    return clock_base_ + simulated_time_;
  }

  /// @brief Gets the date the controller takes as today.
  [[nodiscard]] std::chrono::year_month_day GetToday() const { return today_; }

  /// @brief Sets how often the controller saves screen time alone (by the real clock). Takes
  /// effect at the next Initialize(); the default is the controller's.
  void SetStatisticsSaveInterval(std::chrono::milliseconds interval)
  {
    statistics_save_interval_ = interval;
  }

  // --- Component Access ---

  /// @brief Gets the controller.
  [[nodiscard]] AppController& GetController() { return *controller_; }

  /// @brief Gets the mock idle detector.
  [[nodiscard]] MockIdleDetector& GetIdleDetector() { return *idle_detector_; }

  /// @brief Gets the mock DND detector.
  [[nodiscard]] MockDndDetector& GetDndDetector() { return *dnd_detector_; }

  /// @brief Gets the mock notification manager.
  [[nodiscard]] MockNotificationManager& GetNotificationManager() { return *notification_manager_; }

  /// @brief Gets the mock monitor manager.
  [[nodiscard]] MockMonitorManager& GetMonitorManager() { return *monitor_manager_; }

  /// @brief Gets the mock tray icon.
  [[nodiscard]] MockTrayIcon& GetTrayIcon() { return *tray_icon_; }

  /// @brief Gets the mock Start with Windows setting.
  [[nodiscard]] MockLaunchAtLogin& GetLaunchAtLogin() { return *launch_at_login_; }

  /// @brief Gets the mock that records opened links.
  [[nodiscard]] MockUrlOpener& GetUrlOpener() { return *url_opener_; }

  /// @brief Gets the mock that records played sounds.
  [[nodiscard]] MockSoundPlayer& GetSoundPlayer() { return *sound_player_; }

  /// @brief Runs the tasks the controller posted to the event loop, then updates statistics.
  void Pump();

private:
  /// @brief Hands out a mock the harness created, or a new one if the controller asks again.
  template <typename Mock, typename Interface>
  std::unique_ptr<Interface> TakeMock(std::unique_ptr<Mock>& pending, Mock*& current);

  /// @brief Resets the harness and creates the mocks for a new controller.
  void PrepareController(const std::function<void()>& before_start);

  /// @brief Creates and starts a controller that reads the config file.
  /// @return False if it did not initialize.
  bool StartController();

  /// @brief Destroys the controller after draining its event loop tasks.
  void DestroyController();

  /// @brief Updates the statistics that count state changes.
  void Observe();

  std::filesystem::path temp_dir_;
  std::filesystem::path config_path_;
  DurationMs simulated_time_{0};
  std::chrono::year_month_day today_ = kFirstDay;
  std::chrono::system_clock::time_point clock_base_;
  std::optional<std::chrono::milliseconds> statistics_save_interval_;

  // Created per Initialize(); owned here until the controller asks for them.
  std::unique_ptr<MockIdleDetector> pending_idle_detector_;
  std::unique_ptr<MockDndDetector> pending_dnd_detector_;
  std::unique_ptr<MockCallDetector> pending_call_detector_;
  std::unique_ptr<MockNotificationManager> pending_notification_manager_;
  std::unique_ptr<MockMonitorManager> pending_monitor_manager_;
  std::unique_ptr<MockTrayIcon> pending_tray_icon_;
  std::unique_ptr<MockLaunchAtLogin> pending_launch_at_login_;
  std::unique_ptr<MockUrlOpener> pending_url_opener_;
  std::unique_ptr<MockSoundPlayer> pending_sound_player_;
  MockIdleDetector* idle_detector_ = nullptr;
  MockDndDetector* dnd_detector_ = nullptr;
  MockCallDetector* call_detector_ = nullptr;
  MockNotificationManager* notification_manager_ = nullptr;
  MockMonitorManager* monitor_manager_ = nullptr;
  MockTrayIcon* tray_icon_ = nullptr;
  MockLaunchAtLogin* launch_at_login_ = nullptr;
  MockUrlOpener* url_opener_ = nullptr;
  MockSoundPlayer* sound_player_ = nullptr;

  std::unique_ptr<AppController> controller_;

  // Statistics counted by the harness, and baselines for the controller's own counters.
  TestStats counted_;
  int skipped_baseline_ = 0;
  int suppressed_baseline_ = 0;
  State last_state_ = State::kIdle;
  bool last_paused_by_idle_ = false;
  bool last_overlay_visible_ = false;
  int last_show_count_ = 0;
  bool invariant_reported_ = false;
};

}  // namespace blinkbreak::testing

#endif  // BLINKBREAK_TESTS_TEST_HARNESS_HPP
