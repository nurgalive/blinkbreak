// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file app_controller.hpp
/// @brief Main application controller connecting UI and core logic.

#ifndef BLINKBREAK_UI_APP_CONTROLLER_HPP
#define BLINKBREAK_UI_APP_CONTROLLER_HPP

#include <slint.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "core/break_scheduler.hpp"
#include "core/break_timeline.hpp"
#include "core/config_manager.hpp"
#include "core/message_list.hpp"
#include "core/saved_state.hpp"
#include "core/state_machine.hpp"
#include "core/usage_history.hpp"
#include "core/usage_report.hpp"
#include "overlay_manager.hpp"
#include "tray_manager.hpp"

// Forward declaration of Slint generated types
namespace slint
{
template <typename T>
class ComponentHandle;

template <typename T>
class ComponentWeakHandle;
}  // namespace slint

namespace blinkbreak_main_window_ui
{
class MainWindow;
struct StatisticsCalendarDay;
struct StatisticsCalendarMonth;
struct StatisticsColumn;
struct CallApp;
struct CycleStep;
}  // namespace blinkbreak_main_window_ui

namespace blinkbreak
{

using blinkbreak_main_window_ui::MainWindow;

namespace platform
{
class IMonitorManager;
class IIdleDetector;
class INotificationManager;
class ICallDetector;
class IDndDetector;
class ITrayIcon;
class ILaunchAtLogin;
class IUrlOpener;
class ISoundPlayer;
enum class NotificationAction;
}  // namespace platform

/// @brief Creates the platform services AppController uses.
///
/// An empty member falls back to the matching platform::Create*() function (for the tray icon,
/// to TrayManager's choice). Tests fill them with test doubles.
struct PlatformFactories
{
  std::function<std::unique_ptr<platform::IMonitorManager>()>
      monitor_manager;                                                      ///< Lists the monitors.
  std::function<std::unique_ptr<platform::IIdleDetector>()> idle_detector;  ///< Notices idle time.
  std::function<std::unique_ptr<platform::INotificationManager>()>
      notification_manager;  ///< Shows toasts.
  std::function<std::unique_ptr<platform::IDndDetector>()>
      dnd_detector;  ///< Notices Do Not Disturb.
  std::function<std::unique_ptr<platform::ICallDetector>()> call_detector;  ///< Notices calls.
  std::function<std::unique_ptr<platform::ITrayIcon>()> tray_icon;  ///< Shows the tray icon.
  std::function<std::unique_ptr<platform::ILaunchAtLogin>()>
      launch_at_login;  ///< Starts the app with Windows.
  std::function<std::unique_ptr<platform::IUrlOpener>()> url_opener;      ///< Opens links.
  std::function<std::unique_ptr<platform::ISoundPlayer>()> sound_player;  ///< Plays the end sound.
};

/// @brief Construction options for AppController.
struct AppControllerOptions
{
  /// The config file; empty means ConfigManager::GetDefaultPath().
  std::filesystem::path config_path;

  /// The platform services; empty members use the real ones.
  PlatformFactories platform;

  /// Whether Start() runs the timer thread. Tests turn it off and call Tick() instead.
  bool run_timer_thread = true;

  /// Today's date for the usage history; empty means the local date (LocalToday()). Tests set it
  /// to move to another day.
  std::function<std::chrono::year_month_day()> today;

  /// The wall clock for pauses that end on their own; empty means the system clock.
  std::function<std::chrono::system_clock::time_point()> now;

  /// How often screen time alone is written to statistics.json, by the real clock. Counted
  /// breaks are written at once. Tests shorten it.
  std::chrono::milliseconds statistics_save_interval = std::chrono::minutes(1);
};

/// @brief Main application controller.
///
/// The AppController orchestrates the interaction between the UI,
/// state machine, break scheduler, and configuration. It manages
/// the timer thread and ensures thread-safe updates to the UI.
class AppController
{
public:
  /// @brief Constructs the application controller.
  /// @param options Config path, platform services and timer thread; the defaults run the app.
  explicit AppController(AppControllerOptions options = {});

  /// @brief Destructor - stops all threads.
  ~AppController();

  // Non-copyable, non-movable
  AppController(const AppController&) = delete;
  AppController& operator=(const AppController&) = delete;
  AppController(AppController&&) = delete;
  AppController& operator=(AppController&&) = delete;

  /// @brief Initializes the controller with configuration.
  /// @return True if initialization succeeded.
  bool Initialize();

  /// @brief Runs the app: Start(), then the Slint event loop until Quit, then Stop().
  /// @return Exit code.
  int Run();

  /// @brief Starts the timer thread (unless disabled in the options) and the idle detector,
  ///        auto-starts the timers if configured, and shows the tray icon and the main window.
  ///        Call it on the UI thread after Initialize().
  void Start();

  /// @brief Stops the timer thread and the idle detector.
  void Stop();

  /// @brief Advances the break timers by @p elapsed and posts a UI refresh to the event loop.
  ///
  /// The timer thread calls it every 100 ms. Tests that turn the thread off call it instead.
  void Tick(DurationMs elapsed);

  /// @brief Handles a gap of @p away between two ticks, which means that the PC slept.
  ///
  /// The user was away, so the time is neither screen time nor progress towards a break. It does
  /// count as idle time (see IdleConfig), and a break that was active goes on during it. The
  /// timer thread calls it instead of Tick().
  void TickAfterSleep(DurationMs away);

  /// @brief Validates, saves and applies a new configuration.
  /// @param updated The configuration to use.
  /// @return The validation or save errors; empty on success, and when @p config equals the
  ///         current configuration (nothing is saved then).
  std::vector<ConfigError> UpdateConfig(const AppConfig& updated);

  /// @brief Shows the main window from the Slint event loop. Safe to call from any thread.
  void ShowMainWindow();

  /// @brief Handles the start/resume action.
  void OnStart();

  /// @brief Handles the pause action.
  void OnPause();

  /// @brief Pauses the timers until the end of @p length, when they go on by themselves.
  /// @details Also sets or changes the end of a pause that is already on. Does nothing before the
  /// timers were started and during a break.
  void OnTimedPause(TimedPause length);

  /// @brief Handles the skip action.
  void OnSkip();

  /// @brief Handles the snooze action.
  void OnSnooze();

  /// @brief Handles the reset action.
  void OnReset();

  /// @brief Starts the next break now, from the Timer tab's Break now button.
  /// @details Only while the timers run or a break is snoozed. Do Not Disturb does not hold back a
  /// break the user asked for.
  void OnBreakNow();

  /// @brief Skips the next break before it starts, from the tray menu.
  /// @details Counts as a skipped break, and ends a snooze. Does nothing if the settings do not
  /// allow skipping, and unless the timers run or a break is snoozed.
  void OnSkipNextBreak();

  /// @brief Puts the next break off by the snooze time, from the Timer tab.
  /// @details The breaks after it move too. Does nothing if the settings do not allow snoozing,
  /// and unless the timers run or a break is snoozed.
  void OnPostponeNextBreak();

  /// @brief Shows the break screen for a few seconds, with the settings that are saved.
  /// @details Not a break: the timers run on and nothing is counted. A break that is due during
  /// the preview replaces it. Does nothing during a break.
  void OnPreviewBreak();

  /// @brief Closes the preview of the break screen, if one is shown.
  void OnClosePreview();

  /// @brief Switches the main window to the settings tab.
  void OnOpenSettings();

  /// @brief Saves settings from the embedded settings tab.
  /// @details Called when the user toggles a switch or commits a number field. Does nothing
  /// when the settings tab still matches the current config.
  void OnSaveSettings();

  /// @brief The messages of a break type in the settings tab. Used on the UI thread only.
  struct MessageEditor
  {
    /// The fields of the settings tab, with the text the user is typing.
    std::shared_ptr<slint::VectorModel<slint::SharedString>> shown =
        std::make_shared<slint::VectorModel<slint::SharedString>>();
    std::deque<MessageList> undo;  ///< The lists before each change since the app started.
  };

  /// @brief Connects the message lists of the settings tab.
  void WireMessageEditors();

  /// @brief The message editor of a break type.
  [[nodiscard]] MessageEditor& EditorOf(BreakType type);

  /// @brief The messages of a break type in the config.
  [[nodiscard]] MessageList SavedMessages(BreakType type) const;

  /// @brief Saves a change the user made to the messages of a break type, so that it can be taken
  /// back, or shows why it cannot be made.
  /// @return False if there was an error.
  bool ChangeMessages(BreakType type, const std::expected<MessageList, std::string>& changed);

  /// @brief Takes back the last change to the messages of a break type.
  void UndoMessages(BreakType type);

  /// @brief Writes the messages of a break type to the config. Shows the error if that fails.
  bool SaveMessages(BreakType type, const MessageList& messages);

  /// @brief Shows the messages of a break type as they are saved.
  void ShowMessages(BreakType type);

  /// @brief Shows an error below the messages of a break type; an empty text removes it.
  void ShowMessagesError(BreakType type, const std::string& error);

  /// @brief Shows the apps that used the microphone or camera lately, and those that are ignored.
  /// @details An app that is in the list stays there until the app ends, so that a click cannot
  /// remove its own switch. UI thread.
  void ShowCallApps();

  /// @brief Saves whether the app in a row of that list is ignored, as its switch shows.
  void OnCallAppToggled(int row);

  /// @brief Plays the sound that is chosen in the settings tab.
  void OnPreviewSound();

  /// @brief Turns Start with Windows on or off as the settings tab's switch shows.
  /// @details The setting lives in Windows, not in the config. Afterwards the switch shows what
  /// Windows has, so a change Windows refused is undone with an error under the switch.
  void OnStartWithWindowsChanged();

  /// @brief Populates the embedded settings tab from the current config.
  void PopulateSettingsTab();

  /// @brief Clears every error message in the settings tab.
  void ClearSettingsErrors();

  /// @brief Shows @p error next to the settings field it names, or below the form.
  void ShowSettingsError(const ConfigError& error);

  /// @brief Handles quit action from tray menu.
  void OnQuit();

  /// @brief Gets formatted time remaining string.
  /// @return Time in "MM:SS" format.
  [[nodiscard]] std::string GetTimeRemainingString() const;

  /// @brief Gets formatted time remaining until the next short break.
  /// @return Time in "MM:SS" format.
  [[nodiscard]] std::string GetTimeUntilShortBreakString() const;

  /// @brief Gets formatted time remaining until the next long break.
  /// @return Time in "MM:SS" format.
  [[nodiscard]] std::string GetTimeUntilLongBreakString() const;

  /// @brief Gets formatted tracked time string.
  /// @return Time in "MM:SS" format.
  [[nodiscard]] std::string GetTrackedTimeString() const;

  /// @brief Gets the current short-break progress (0.0 - 1.0).
  /// @return Progress value.
  [[nodiscard]] float GetShortProgress() const;

  /// @brief Gets the current long-break progress (0.0 - 1.0).
  /// @return Progress value.
  [[nodiscard]] float GetLongProgress() const;

  /// @brief Gets the count of completed short breaks.
  /// @return Count of short breaks.
  [[nodiscard]] int GetShortBreakCount() const;

  /// @brief Gets the count of completed long breaks.
  /// @return Count of long breaks.
  [[nodiscard]] int GetLongBreakCount() const;

  /// @brief Gets the count of skipped short breaks.
  /// @return Count of skipped short breaks.
  [[nodiscard]] int GetShortSkippedCount() const;

  /// @brief Gets the count of skipped long breaks.
  /// @return Count of skipped long breaks.
  [[nodiscard]] int GetLongSkippedCount() const;

  /// @brief Gets the current status text.
  /// @return Status string.
  [[nodiscard]] std::string GetStatusText() const;

  /// @brief Gets the state machine's current state.
  [[nodiscard]] State GetState() const;

  /// @brief Gets a copy of the current configuration.
  [[nodiscard]] AppConfig GetConfig() const;

  /// @brief Whether the timers are paused because the user went idle.
  [[nodiscard]] bool IsPausedByIdle() const;

  /// @brief Whether the break screen is shown as a preview, without a break.
  [[nodiscard]] bool IsPreviewingBreak() const;

  /// @brief When the timers go on by themselves, during a timed pause.
  [[nodiscard]] std::optional<std::chrono::system_clock::time_point> GetPauseEnd() const;

  /// @brief Gets the time until the next break, if the timers run.
  [[nodiscard]] std::optional<Duration> GetTimeUntilNextBreak() const;

  /// @brief Gets the type of the next break.
  [[nodiscard]] BreakType GetNextBreakType() const;

  /// @brief Gets the count of short breaks counted as taken because the user was idle.
  [[nodiscard]] int GetShortIdleSkippedCount() const;

  /// @brief Gets the count of long breaks counted as taken because the user was idle.
  [[nodiscard]] int GetLongIdleSkippedCount() const;

  /// @brief Gets the count of breaks suppressed by Do Not Disturb or a full-screen app.
  [[nodiscard]] int GetSuppressedBreakCount() const;

  /// @brief Gets a copy of the usage history, which statistics.json holds.
  [[nodiscard]] UsageHistory GetUsageHistory() const;

  /// @brief Gets the overlay manager; null before Initialize().
  [[nodiscard]] const OverlayManager* GetOverlayManager() const { return overlay_manager_.get(); }

  /// @brief Gets the main window; null before Initialize(). Use it on the UI thread.
  [[nodiscard]] const slint::ComponentHandle<MainWindow>* GetMainWindow() const
  {
    return main_window_.get();
  }

private:
  /// @brief Gets the current state snapshot.
  /// @return Current state.
  [[nodiscard]] State GetCurrentStateSnapshot() const;

  /// @brief Timer thread function.
  void TimerThreadFunc();

  /// @brief Creates the idle detector and relays its callbacks to the UI thread.
  [[nodiscard]] std::unique_ptr<platform::IIdleDetector> CreateIdleDetector();

  /// @brief Sets the scheduler's warning callback for @p notification. Hold scheduler_mutex_.
  void SetWarningCallback(const NotificationConfig& notification);

  /// @brief Applies a validated, saved configuration to the running components.
  void ApplyConfig(const AppConfig& updated);

  /// @brief Loads the config file into config_. Settings that cannot be used get their default,
  /// and config_notice_ then tells the user about it.
  void LoadConfig();

  /// @brief Shows the current state in the tray, the overlays and the main window, and ends a
  /// timed pause that is over. UI thread.
  void UpdateUI();

  /// @brief Starts the timers when the app starts, and goes on with a timed pause that was on when
  /// it was closed. UI thread.
  void StartWithSavedPause();

  /// @brief Pauses the timers until @p end, or moves the end of a pause that is already on.
  /// UI thread.
  void PauseUntil(std::chrono::system_clock::time_point end);

  /// @brief Writes state.json when the end of the timed pause has changed. UI thread. Do not hold
  /// mutex_.
  void PersistSavedState();

  /// @brief Lets the timers go on when a timed pause is over. If the user is away then, the pause
  /// becomes an idle pause, which ends when they come back. UI thread.
  void EndTimedPauseIfOver();

  /// @brief Starts the timers or ends any pause, without updating the UI.
  /// @return False if they run already or a break is active.
  bool StartTimers();

  /// @brief Handles the end of a break, posted by the scheduler's callback. UI thread.
  /// @param play_sound Whether the user should hear that the break is over, if the settings have
  /// a sound for it. Not after a skip, which the user knows about.
  void OnBreakOver(bool play_sound);

  /// @brief Pauses running timers because the user is away. UI thread.
  void PauseForIdle();

  /// @brief Whether the user is idle and the settings pause the timers then.
  [[nodiscard]] bool PausesForIdleNow() const;

  /// @brief Resets the timers once @p idle reaches the reset thresholds or the PC has been locked
  /// for as long as the break, and counts the breaks as taken, unless breaks were off anyway. Each
  /// absence counts once. Hold scheduler_mutex_ and mutex_.
  void ApplyIdleResets(std::chrono::milliseconds idle);

  /// @brief Counts a break that ended or was skipped before it started. Hold mutex_.
  /// @param type The type of the break.
  /// @param taken Whether it ran to its end.
  void CountBreak(BreakType type, bool taken);

  /// @brief What the Timer tab and the tray say about the timers. Hold mutex_.
  [[nodiscard]] std::string StatusTextLocked() const;

  /// @brief The line over the countdown on the Timer tab. Hold mutex_.
  [[nodiscard]] std::string CountdownCaptionLocked() const;

  /// @brief Puts a break that is over on the timeline; after a long one, that starts over. Hold
  /// both mutexes, and call it before the timers start again.
  void RecordPastBreakLocked(BreakType type, std::chrono::system_clock::time_point at, bool taken);

  /// @brief Builds the timeline of the Timer tab again. Hold both mutexes, and not during a break.
  void UpdateTimelineLocked();

  /// @brief Forgets the toast for the next break and a button pressed on it. Hold mutex_.
  /// @return The toast, which the caller hides without the locks, or -1.
  [[nodiscard]] int64_t TakeToastLocked();

  /// @brief Shows the usage history in the Statistics tab when it, the day or the shown period
  /// changed since it was last shown. Call it on the UI thread without holding mutex_.
  void UpdateStatisticsView();

  /// @brief Shows the @p period that holds @p date in the Statistics tab. A date in the current
  /// period or later shows the current one, which then moves on with the days. UI thread.
  void ShowStatisticsPeriod(UsagePeriod period, std::chrono::year_month_day date);

  /// @brief Handles a click on a chart column: a month of the year opens that month, a day of
  /// the month opens its week. UI thread.
  void OnStatisticsColumnOpened(int index);

  /// @brief Handles a click on a day of the year calendar: opens its week. UI thread.
  void OnStatisticsCalendarDayOpened(int index);

  /// @brief Deletes the usage history, after the user confirmed it on the Statistics tab. The
  /// timer thread writes the empty history at its next tick. UI thread.
  void OnClearUsageHistory();

  /// @brief Handles the idle detector's idle event, relayed to the UI thread.
  void OnUserIdle();

  /// @brief Handles the idle detector's active event, relayed to the UI thread.
  void OnUserActive();

  /// @brief Handles user actions from notifications.
  void OnNotificationAction(platform::NotificationAction action);

  /// @brief Shows a pre-break toast notification.
  void ShowPreBreakNotification(BreakType type, Duration time_until);

  /// @brief Ensures the notification backend exists and is initialized.
  /// @return True when notifications can be shown.
  [[nodiscard]] bool EnsureNotificationManagerInitialized();

  /// @brief Starts or stops live DND monitoring based on current needs.
  /// @param should_enable Whether DND polling is required.
  void EnsureDndDetectorState(bool should_enable);

  /// @brief Starts or stops looking for calls.
  void EnsureCallDetectorState(bool should_enable);

  /// @brief Whether the user is in a call that holds breaks back. Any thread.
  [[nodiscard]] bool IsInCall() const;

  /// @brief Applies the configured theme to the main window.
  void ApplyThemeToMainWindow();

  /// @brief Applies the suppression policy to the DND detector's cached state. Never blocks.
  /// @param respect_dnd Whether actual DND/Focus states should be respected.
  /// @param respect_fullscreen Whether fullscreen/presentation states should be respected.
  /// @return Latest DND state plus whether BlinkBreak should suppress UI.
  [[nodiscard]] std::pair<platform::DndState, bool> EvaluateDndSuppression(bool respect_dnd,
                                                                           bool respect_fullscreen);

  /// @brief The wall clock, from the options or the system.
  [[nodiscard]] std::chrono::system_clock::time_point Now() const;

  /// @brief Today's date, from the options or the local clock.
  [[nodiscard]] std::chrono::year_month_day Today() const;

  /// @brief Writes the usage history to statistics.json when a break was counted or the history
  /// cleared, or when time was tracked and the save interval has passed; with @p final_save,
  /// after any change. Do not hold mutex_. Call it on the timer thread, or once the timer thread
  /// has stopped, so that only one thread writes the file.
  void PersistUsageHistory(bool final_save);

  /// @brief Formats duration as MM:SS string.
  /// @param duration The duration to format.
  /// @return Formatted string.
  [[nodiscard]] static std::string FormatDuration(Duration duration);

  AppControllerOptions options_;
  std::unique_ptr<ConfigManager> config_manager_;
  std::unique_ptr<StateMachine> state_machine_;
  std::unique_ptr<BreakScheduler> scheduler_;
  std::unique_ptr<TrayManager> tray_manager_;
  std::unique_ptr<OverlayManager> overlay_manager_;
  std::shared_ptr<platform::IMonitorManager> monitor_manager_;
  std::unique_ptr<platform::IIdleDetector> idle_detector_;
  std::unique_ptr<platform::INotificationManager> notification_manager_;
  std::unique_ptr<platform::IDndDetector> dnd_detector_;
  /// Set once in Initialize(), because the timer thread reads it; turning it off only stops it.
  std::unique_ptr<platform::ICallDetector> call_detector_;
  std::unique_ptr<platform::ILaunchAtLogin> launch_at_login_;
  std::unique_ptr<platform::IUrlOpener> url_opener_;
  std::unique_ptr<platform::ISoundPlayer> sound_player_;
  AppConfig config_;
  /// What was wrong with the config file at startup, shown in the settings tab until the next
  /// save replaces the file. Used on the UI thread only.
  std::string config_notice_;
  MessageEditor short_messages_;
  MessageEditor long_messages_;
  /// The apps in the settings tab that can be ignored during calls, and the id of each row. Used
  /// on the UI thread only.
  std::shared_ptr<slint::VectorModel<blinkbreak_main_window_ui::CallApp>> call_apps_model_;
  std::vector<std::string> call_app_ids_;
  std::filesystem::path config_path_;

  std::unique_ptr<slint::ComponentHandle<MainWindow>> main_window_;
  std::unique_ptr<slint::ComponentWeakHandle<MainWindow>> main_window_weak_;
  std::thread timer_thread_;
  std::atomic<bool> running_;
  // Lock order: scheduler_mutex_, then the StateMachine's internal mutex (its state change
  // callback locks mutex_), then mutex_. A state transition and the matching scheduler call
  // happen under one scheduler_mutex_ lock.
  mutable std::mutex mutex_;
  mutable std::mutex scheduler_mutex_;

  // Cached UI state
  std::string time_until_short_;
  std::string time_until_long_;
  std::string tracked_time_;
  Duration tracked_duration_;
  DurationMs tracked_duration_ms_;
  float short_progress_;
  float long_progress_;
  int short_break_count_;
  int long_break_count_;
  int short_skipped_count_;
  int long_skipped_count_;
  int short_idle_skipped_count_;
  int long_idle_skipped_count_;
  int suppressed_break_count_;
  std::vector<PastBreak> cycle_breaks_;  ///< The short breaks since the last long one.
  std::chrono::system_clock::time_point break_started_at_;
  BreakTimeline timeline_;  ///< As the Timer tab shows it. It stays the same during a break.
  bool skip_in_progress_;
  bool break_requested_ = false;  ///< Set while OnBreakNow() starts a break.
  std::optional<BreakType> pending_notification_break_;
  std::optional<platform::NotificationAction> pending_notification_action_;
  int64_t active_toast_id_;
  bool waking_up_ = false;  ///< Set while TickAfterSleep() moves the scheduler on.

  /// What the window, the tray and the break screen show that changes as time passes.
  struct ShownTimes
  {
    Duration short_left{};
    Duration long_left{};
    std::optional<Duration> break_left;
    std::optional<BreakType> held_break;
    bool in_call = false;

    bool operator==(const ShownTimes&) const = default;  ///< Compares every member.
  };
  /// As of the last UpdateUI() that Tick() asked for, and the time since then. Used by Tick() only.
  ShownTimes shown_times_;
  DurationMs since_ui_update_{0};
  State current_state_;
  bool is_running_;
  bool is_paused_by_idle_;
  /// The end of a timed pause, by the wall clock, so that sleep counts too.
  std::optional<std::chrono::system_clock::time_point> pause_until_;
  /// What state.json holds. Used on the UI thread only.
  SavedState saved_state_;
  std::filesystem::path saved_state_path_;
  /// When the preview of the break screen closes by itself, while it is shown.
  std::optional<std::chrono::system_clock::time_point> preview_until_;
  bool show_idle_timer_;
  std::string idle_time_;
  bool reset_short_on_idle_triggered_;  ///< Tracks if short reset on idle was triggered.
  bool reset_long_on_idle_triggered_;   ///< Tracks if long reset on idle was triggered.
  /// How long the PC has been locked, as UpdateUI() last saw it; zero while it is not.
  std::chrono::milliseconds locked_time_{0};
  /// The break that waits for the end of a call, as UpdateUI() last saw it.
  std::optional<BreakType> held_break_;

  // Usage history, guarded by mutex_ except for the path, which Initialize() sets.
  UsageHistory usage_history_;
  std::filesystem::path statistics_path_;
  /// A break was counted or the history cleared since the last save.
  bool usage_save_due_ = false;
  DurationMs usage_time_unsaved_{0};                      ///< Time tracked since the last save.
  std::chrono::steady_clock::time_point usage_saved_at_;  ///< When the history was last saved.
  bool usage_save_failing_ = false;   ///< The last save failed. Only PersistUsageHistory() uses it.
  std::uint64_t usage_revision_ = 0;  ///< Grows when a number the Statistics tab shows changes.
  std::int64_t usage_tracked_minutes_ = -1;  ///< Today's tracked minutes at the last revision.

  // What the Statistics tab shows. The shown revision and day are guarded by mutex_; the rest
  // is used on the UI thread only.
  std::optional<std::uint64_t> shown_usage_revision_;
  std::optional<std::chrono::year_month_day> shown_usage_day_;
  UsagePeriod statistics_period_ = UsagePeriod::kWeek;
  /// The first day of the shown period, or nullopt for the current one.
  std::optional<std::chrono::year_month_day> statistics_date_;
  bool statistics_can_go_back_ = false;  ///< The history has days before the shown period.
  std::shared_ptr<slint::VectorModel<blinkbreak_main_window_ui::CycleStep>> cycle_steps_model_;
  std::shared_ptr<slint::VectorModel<blinkbreak_main_window_ui::StatisticsColumn>>
      statistics_columns_model_;
  std::shared_ptr<slint::VectorModel<blinkbreak_main_window_ui::StatisticsCalendarDay>>
      statistics_calendar_model_;
  std::shared_ptr<slint::VectorModel<blinkbreak_main_window_ui::StatisticsCalendarMonth>>
      statistics_months_model_;
};

}  // namespace blinkbreak

#endif  // BLINKBREAK_UI_APP_CONTROLLER_HPP
