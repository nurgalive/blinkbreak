// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file app_controller.cpp
/// @brief Implementation of the AppController class.

#include "app_controller.hpp"

#include <slint.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include <spdlog/spdlog.h>

#include "blinkbreak/app_id.hpp"
#include "blinkbreak/path_text.hpp"
#include "blinkbreak/version.hpp"
#include "core/break_sounds.hpp"
#include "core/build_info.hpp"
#include "core/local_time.hpp"
#include "core/settings_form.hpp"
#include "core/usage_report.hpp"
#include "main_window.h"
#include "platform/platform_interface.hpp"
#include "tray_manager.hpp"
#include "ui_thread.hpp"

namespace blinkbreak
{

using namespace std::chrono_literals;

namespace
{
std::string ToStdString(const slint::SharedString& value)
{
  return std::string(value.data(), value.size());
}

bool EnvFlagEnabled(const char* name)
{
  const char* value = std::getenv(name);
  return value != nullptr && value[0] != '\0' && value[0] != '0';
}

/// @brief Calls @p factory, or @p fallback when the factory is empty.
template <typename T>
std::unique_ptr<T> CreateWith(const std::function<std::unique_ptr<T>()>& factory,
                              std::unique_ptr<T> (*fallback)())
{
  return factory ? factory() : fallback();
}

using blinkbreak_main_window_ui::CallApp;
using blinkbreak_main_window_ui::CycleStep;
using blinkbreak_main_window_ui::StatisticsCalendarDay;
using blinkbreak_main_window_ui::StatisticsCalendarMonth;
using blinkbreak_main_window_ui::StatisticsColumn;
using blinkbreak_main_window_ui::StatisticsSummary;

/// The page TrayManager's Settings item opens: Timer, Statistics, Settings.
constexpr int kSettingsTab = 2;

/// How long after a call a break that waited for its end comes. The settings tab names this time.
constexpr Duration kDelayAfterCall{60};

/// How often the window and the tray are updated while no time on them changes, for what depends on
/// the clock or on Windows: the idle time, the end of a timed pause, the date.
constexpr DurationMs kUiUpdateInterval = 1s;

/// The timer thread ticks every 100 ms. A gap this long means that the PC slept in between.
constexpr DurationMs kSleepGap = 10s;

/// How long a preview of the break screen stays. The settings tab names this time.
constexpr Duration kPreviewLength = 10s;

/// How much of @p total has passed when @p left is left, from 0 to 1.
float Progress(Duration left, Duration total)
{
  return total.count() > 0
             ? 1.0f - (static_cast<float>(left.count()) / static_cast<float>(total.count()))
             : 0.0f;
}

int WholeMinutes(std::int64_t seconds)
{
  return static_cast<int>(
      std::clamp<std::int64_t>(seconds / 60, 0, std::numeric_limits<int>::max()));
}

/// @param show_time Whether the time of a break that is still to come is known.
CycleStep ToCycleStep(const TimelineStep& step, bool show_time)
{
  CycleStep row{};
  row.is_long = step.type == BreakType::kLong;
  row.next = step.state == TimelineStepState::kNext;
  row.taken = step.state == TimelineStepState::kTaken;
  row.past = row.taken || step.state == TimelineStepState::kSkipped;
  if (show_time || row.past)
  {
    row.time = slint::SharedString(FormatLocalTime(step.at));
  }
  row.start = static_cast<float>(step.start);
  row.end = static_cast<float>(step.end);
  row.fill = static_cast<float>(step.fill);
  return row;
}

/// The time until a break in words, for "Long break in ...".
std::string WaitText(Duration wait)
{
  return wait < Duration(60) ? "less than a minute" : FormatTrackedTime(wait.count());
}

/// "+5 min", or "+1:30 min" for a time that is not whole minutes.
std::string PostponeLabel(Duration duration)
{
  const auto minutes = duration.count() / 60;
  const auto seconds = duration.count() % 60;
  return seconds == 0 ? std::format("+{} min", minutes)
                      : std::format("+{}:{:02} min", minutes, seconds);
}

StatisticsColumn ToStatisticsColumn(const ChartColumn& column)
{
  StatisticsColumn row{};
  row.label = slint::SharedString(column.label);
  row.date = slint::SharedString(column.date);
  row.taken = column.taken;
  row.skipped = column.skipped;
  row.minutes = WholeMinutes(column.tracked_seconds);
  row.breaks_detail = slint::SharedString(column.breaks_detail);
  row.time_detail = slint::SharedString(column.time_detail);
  row.future = column.future;
  return row;
}

StatisticsCalendarDay ToStatisticsCalendarDay(const CalendarDay& day)
{
  StatisticsCalendarDay row{};
  row.level = day.level;
  row.in_year = day.in_year;
  row.future = day.future;
  row.detail = slint::SharedString(day.detail);
  return row;
}

StatisticsCalendarMonth ToStatisticsCalendarMonth(const CalendarMonth& month)
{
  StatisticsCalendarMonth row{};
  row.label = slint::SharedString(month.label);
  row.week = month.week;
  return row;
}

/// What the Statistics tab shows of @p report, apart from its rows.
StatisticsSummary ToStatisticsSummary(const PeriodReport& report, std::chrono::year_month_day today,
                                      bool can_go_back, bool has_history)
{
  StatisticsSummary summary{};
  summary.period = static_cast<int>(report.period);
  summary.title = slint::SharedString(report.title);
  summary.is_current = report.first <= today && today <= report.last;
  summary.can_go_back = can_go_back;
  summary.can_go_forward = report.last < today;
  summary.taken = report.breaks_taken;
  summary.skipped = report.breaks_skipped;
  summary.tracked = slint::SharedString(report.tracked_time);
  summary.tracked_minutes = WholeMinutes(report.tracked_seconds);
  summary.daily_average = slint::SharedString(report.daily_average);
  summary.current_column = report.current_column.value_or(-1);
  summary.breaks_axis_max = report.breaks_axis.max;
  summary.breaks_axis_step = report.breaks_axis.step;
  summary.time_axis_max = report.time_axis.max;
  summary.time_axis_step = report.time_axis.step;
  // A year's columns are months, which a daily average does not compare with.
  summary.average_minutes = report.period != UsagePeriod::kYear && report.average_seconds
                                ? WholeMinutes(*report.average_seconds)
                                : 0;
  summary.calendar_weeks = report.calendar.weeks;
  summary.calendar_today = report.calendar.today.value_or(-1);
  summary.has_history = has_history;
  return summary;
}

/// Puts @p items into @p model, converted by @p convert. Only the rows that differ change, so a
/// chart keeps its columns instead of building them again every minute.
template <typename Row, typename Item, typename Convert>
void ShowRows(slint::VectorModel<Row>& model, const std::vector<Item>& items, Convert convert)
{
  std::vector<Row> rows;
  rows.reserve(items.size());
  for (const Item& item : items)
  {
    rows.push_back(convert(item));
  }

  if (model.row_count() != rows.size())
  {
    model.set_vector(std::move(rows));
    return;
  }
  for (std::size_t i = 0; i < rows.size(); ++i)
  {
    if (model.row_data(i) != rows[i])
    {
      model.set_row_data(i, rows[i]);
    }
  }
}

template <typename T>
void ApplyThemeProperties(const slint::ComponentHandle<T>& component, const ThemeConfig& theme)
{
  component->set_theme_follow_system(theme.follow_system);
  component->set_theme_dark_mode(theme.dark_mode);
}

}  // namespace

AppController::AppController(AppControllerOptions options)
    : options_(std::move(options)),
      running_(false),
      short_progress_(0.0f),
      long_progress_(0.0f),
      short_break_count_(0),
      long_break_count_(0),
      short_skipped_count_(0),
      long_skipped_count_(0),
      short_idle_skipped_count_(0),
      long_idle_skipped_count_(0),
      suppressed_break_count_(0),
      tracked_duration_(Duration::zero()),
      tracked_duration_ms_(DurationMs::zero()),
      skip_in_progress_(false),
      pending_notification_break_(std::nullopt),
      pending_notification_action_(std::nullopt),
      active_toast_id_(-1),
      current_state_(State::kIdle),
      is_running_(false),
      is_paused_by_idle_(false),
      show_idle_timer_(false),
      idle_time_("00:00"),
      reset_short_on_idle_triggered_(false),
      reset_long_on_idle_triggered_(false)
{
  spdlog::debug("AppController created");
}

AppController::~AppController()
{
  running_.store(false);

  // Stop idle detector first
  if (idle_detector_)
  {
    idle_detector_->Stop();
  }

  // Stop DND detector
  if (dnd_detector_)
  {
    dnd_detector_->Stop();
  }
  if (call_detector_)
  {
    call_detector_->Stop();
  }

  if (timer_thread_.joinable())
  {
    timer_thread_.join();
  }
  PersistUsageHistory(true);
  spdlog::debug("AppController destroyed");
}

bool AppController::Initialize()
{
  spdlog::info("Initializing AppController");

  // Load configuration
  config_manager_ = std::make_unique<ConfigManager>();
  config_path_ =
      options_.config_path.empty() ? ConfigManager::GetDefaultPath() : options_.config_path;

  LoadConfig();

  statistics_path_ = StatisticsPathFor(config_path_);
  usage_history_ = LoadUsageHistory(statistics_path_);
  usage_saved_at_ = std::chrono::steady_clock::now();

  saved_state_path_ = SavedStatePathFor(config_path_);
  saved_state_ = LoadSavedState(saved_state_path_);

  spdlog::info(
      "Notification config: enabled={}, warning_time={}s, respect_dnd={}, respect_fullscreen={}",
      config_.notification.enabled, config_.notification.warning_time.count(),
      config_.notification.respect_dnd, config_.notification.respect_fullscreen);

  spdlog::info(
      "Configured breaks: short[enabled={}, interval={}s, duration={}s] long[enabled={}, "
      "interval={}s, duration={}s]",
      config_.short_break.enabled, config_.short_break.interval.count(),
      config_.short_break.duration.count(), config_.long_break.enabled,
      config_.long_break.interval.count(), config_.long_break.duration.count());

  // Create state machine
  state_machine_ = std::make_unique<StateMachine>();
  state_machine_->SetOnStateChange(
      [this](State old_state, State new_state, const Event&)
      {
        spdlog::info("State: {} -> {}", StateToString(old_state), StateToString(new_state));
        std::lock_guard lock(mutex_);
        current_state_ = new_state;
        is_running_ = (new_state == State::kRunning || new_state == State::kSnoozed);
      });

  // Create break scheduler
  scheduler_ =
      std::make_unique<BreakScheduler>(config_.short_break, config_.long_break, config_.overlay);

  // Create monitor manager
  monitor_manager_ = CreateWith(options_.platform.monitor_manager, &platform::CreateMonitorManager);
  launch_at_login_ = CreateWith(options_.platform.launch_at_login, &platform::CreateLaunchAtLogin);
  url_opener_ = CreateWith(options_.platform.url_opener, &platform::CreateUrlOpener);
  sound_player_ = CreateWith(options_.platform.sound_player, &platform::CreateSoundPlayer);

  // Create overlay manager with multi-monitor support
  overlay_manager_ = std::make_unique<OverlayManager>();
  overlay_manager_->SetMonitorManager(monitor_manager_);
  overlay_manager_->SetShowOnAllMonitors(config_.overlay.show_on_all_monitors);
  overlay_manager_->SetOnSkip([this] { OnSkip(); });
  overlay_manager_->SetOnSnooze([this] { OnSnooze(); });
  overlay_manager_->SetOnClosePreview([this] { OnClosePreview(); });
  overlay_manager_->UpdateOpacity(config_.overlay.opacity);

  // Create idle detector if enabled
  if (config_.idle.enabled)
  {
    idle_detector_ = CreateIdleDetector();
    if (idle_detector_)
    {
      idle_detector_->SetIdleThreshold(
          std::chrono::duration_cast<std::chrono::seconds>(config_.idle.threshold));
      spdlog::info("Idle detection enabled with threshold={}s", config_.idle.threshold.count());
    }
  }
  else
  {
    spdlog::info("Idle detection disabled");
  }

  EnsureDndDetectorState(config_.notification.respect_dnd ||
                         config_.notification.respect_fullscreen);
  call_detector_ = CreateWith(options_.platform.call_detector, &platform::CreateCallDetector);
  if (call_detector_)
  {
    call_detector_->SetIgnoredApps(config_.notification.calls_ignored_apps);
  }
  EnsureCallDetectorState(config_.notification.hold_during_calls);

  scheduler_->SetOnBreakStart(
      [this](const BreakInfo& info)
      {
        // Check DND suppression FIRST - before any state transitions
        bool respect_dnd = false;
        bool respect_fullscreen = false;
        bool requested = false;
        {
          std::lock_guard lock(mutex_);
          respect_dnd = config_.notification.respect_dnd;
          respect_fullscreen = config_.notification.respect_fullscreen;
          requested = break_requested_;
        }

        // A break the user asked for with Break now is shown even in Do Not Disturb.
        const auto [dnd_state, should_suppress] =
            requested ? std::pair{platform::DndState::AcceptsNotifications, false}
                      : EvaluateDndSuppression(respect_dnd, respect_fullscreen);

        if (should_suppress)
        {
          spdlog::info(
              "Break suppressed before overlay: state={}, respect_dnd={}, "
              "respect_fullscreen={}",
              platform::DndStateToString(dnd_state), respect_dnd, respect_fullscreen);
          {
            std::lock_guard lock(mutex_);
            ++suppressed_break_count_;
          }
          // End the break without showing the overlay or changing state.
          // Posted because this callback runs inside BreakScheduler::Update() on the timer
          // thread, which holds scheduler_mutex_ until Update() returns.
          PostToUiThread(
              [this, type = info.type]()
              {
                std::lock_guard scheduler_lock(scheduler_mutex_);
                if (scheduler_ && scheduler_->IsBreakActive())
                {
                  {
                    std::lock_guard lock(mutex_);
                    RecordPastBreakLocked(type, Now(), false);
                  }
                  // Restarts the timers like a skip, without the OnBreakEnd callback.
                  scheduler_->SuppressBreak();
                }
              });
          return;
        }

        spdlog::info("Break started: {}", BreakTypeToString(info.type));

        const auto current_state = GetCurrentStateSnapshot();
        if (current_state == State::kSnoozed)
        {
          state_machine_->ProcessEvent(SnoozeExpiredEvent{});
        }
        else
        {
          state_machine_->ProcessEvent(TimerExpiredEvent{info.type});
        }

        if (notification_manager_)
        {
          int64_t toast_id = -1;
          {
            std::lock_guard lock(mutex_);
            toast_id = active_toast_id_;
            active_toast_id_ = -1;
          }
          if (toast_id >= 0)
          {
            notification_manager_->Hide(toast_id);
          }
        }

        std::optional<platform::NotificationAction> pending_action;
        {
          std::lock_guard lock(mutex_);
          // The break takes the place of a preview.
          preview_until_.reset();
          break_started_at_ = Now();
          if (requested)
          {
            // Break now comes after any toast button the user pressed for this break.
            pending_notification_action_.reset();
            pending_notification_break_.reset();
          }
          else if (pending_notification_action_ && pending_notification_break_ &&
                   *pending_notification_break_ == info.type)
          {
            pending_action = pending_notification_action_;
            pending_notification_action_.reset();
            pending_notification_break_.reset();
          }
        }

        if (pending_action && *pending_action == platform::NotificationAction::SkipBreak)
        {
          PostToUiThread([this]() { OnSkip(); });
          return;
        }
        if (pending_action && *pending_action == platform::NotificationAction::SnoozeBreak)
        {
          PostToUiThread([this]() { OnSnooze(); });
          return;
        }

        float overlay_opacity = 0.7f;
        {
          std::lock_guard lock(mutex_);
          overlay_opacity = config_.overlay.opacity;
        }
        if (overlay_manager_)
        {
          overlay_manager_->UpdateOpacity(overlay_opacity);
          overlay_manager_->Show(info);
        }
      });

  scheduler_->SetOnBreakEnd(
      [this](const BreakInfo& info)
      {
        spdlog::info("Break ended: {}", BreakTypeToString(info.type));
        const bool completed = info.duration.count() > 0;
        bool was_skip = false;
        {
          std::lock_guard lock(mutex_);
          CountBreak(info.type, completed);
          RecordPastBreakLocked(info.type, break_started_at_, completed);
          if (completed)
          {
            // If the PC is locked, this absence has now counted as this break.
            reset_short_on_idle_triggered_ = true;
            reset_long_on_idle_triggered_ |= info.type == BreakType::kLong;
          }
          was_skip = skip_in_progress_;
          skip_in_progress_ = false;
        }
        if (overlay_manager_)
        {
          overlay_manager_->Hide();
        }
        if (was_skip)
        {
          state_machine_->ProcessEvent(SkipEvent{});
        }
        else
        {
          state_machine_->ProcessEvent(BreakCompletedEvent{});
        }

        bool play_sound = false;
        {
          // After a sleep, the break ended long ago.
          std::lock_guard lock(mutex_);
          play_sound = completed && !waking_up_;
        }
        PostToUiThread([this, play_sound]() { OnBreakOver(play_sound); });
      });

  SetWarningCallback(config_.notification);

  // Initialize UI state
  time_until_short_ = FormatDuration(config_.short_break.interval);
  time_until_long_ = FormatDuration(config_.long_break.interval);
  tracked_duration_ = Duration::zero();
  tracked_duration_ms_ = DurationMs::zero();
  tracked_time_ = FormatDuration(tracked_duration_);
  short_progress_ = 0.0f;
  long_progress_ = 0.0f;
  short_break_count_ = 0;
  long_break_count_ = 0;
  short_skipped_count_ = 0;
  long_skipped_count_ = 0;
  short_idle_skipped_count_ = 0;
  long_idle_skipped_count_ = 0;
  skip_in_progress_ = false;
  is_running_ = false;
  show_idle_timer_ = config_.idle.show_timer;
  idle_time_ = "00:00";

  main_window_ = std::make_unique<slint::ComponentHandle<MainWindow>>(MainWindow::create());
  main_window_weak_ = std::make_unique<slint::ComponentWeakHandle<MainWindow>>(*main_window_);
  auto& ui = *main_window_;

  ui->on_start_clicked([this] { OnStart(); });
  ui->on_pause_clicked([this] { OnPause(); });
  ui->on_break_now_clicked([this] { OnBreakNow(); });
  ui->on_postpone_clicked([this] { OnPostponeNextBreak(); });
  cycle_steps_model_ = std::make_shared<slint::VectorModel<CycleStep>>();
  ui->set_cycle_steps(cycle_steps_model_);
  ui->on_settings_changed([this] { OnSaveSettings(); });
  ui->on_preview_sound([this] { OnPreviewSound(); });
  ui->on_preview_break([this] { OnPreviewBreak(); });
  WireMessageEditors();
  call_apps_model_ = std::make_shared<slint::VectorModel<CallApp>>();
  ui->set_call_apps(call_apps_model_);
  ui->on_call_app_toggled([this](int row) { OnCallAppToggled(row); });
  auto sound_names = std::make_shared<slint::VectorModel<slint::SharedString>>();
  for (const BreakSound& sound : kBreakSounds)
  {
    sound_names->push_back(slint::SharedString(sound.name));
  }
  ui->set_sound_names(sound_names);
  ui->on_start_with_windows_changed([this] { OnStartWithWindowsChanged(); });
  ui->on_open_url(
      [this](const slint::SharedString& url)
      {
        if (url_opener_)
        {
          static_cast<void>(url_opener_->Open(std::string(url.data(), url.size())));
        }
      });

  ui->set_app_version(slint::SharedString(kVersionString));
  ui->set_build_date(slint::SharedString(BuildDate()));
  ui->set_build_commit(slint::SharedString(BuildCommit()));

  // Handle window close - hide to tray instead of minimizing/quitting.
  // Use Slint's hide path so the renderer can repaint correctly on restore.
  ui->window().on_close_requested(
      [this]()
      {
        spdlog::debug("Window close requested - hiding to tray");
        return slint::CloseRequestResponse::HideWindow;
      });

  statistics_columns_model_ = std::make_shared<slint::VectorModel<StatisticsColumn>>();
  statistics_calendar_model_ = std::make_shared<slint::VectorModel<StatisticsCalendarDay>>();
  statistics_months_model_ = std::make_shared<slint::VectorModel<StatisticsCalendarMonth>>();
  ui->set_statistics_columns(statistics_columns_model_);
  ui->set_statistics_calendar_days(statistics_calendar_model_);
  ui->set_statistics_calendar_months(statistics_months_model_);
  ui->on_statistics_period_selected(
      [this](int index)
      {
        if (index < static_cast<int>(UsagePeriod::kWeek) ||
            index > static_cast<int>(UsagePeriod::kYear))
        {
          return;
        }
        // A week switches to the month or year of its Thursday, which holds most of its days.
        auto date = statistics_date_.value_or(Today());
        if (statistics_date_ && statistics_period_ == UsagePeriod::kWeek)
        {
          date = std::chrono::year_month_day{std::chrono::sys_days{date} + std::chrono::days{3}};
        }
        ShowStatisticsPeriod(static_cast<UsagePeriod>(index), date);
      });
  ui->on_statistics_previous_period(
      [this]()
      {
        if (statistics_can_go_back_)
        {
          ShowStatisticsPeriod(
              statistics_period_,
              ShiftPeriod(statistics_period_, statistics_date_.value_or(Today()), -1));
        }
      });
  ui->on_statistics_next_period(
      [this]()
      {
        if (statistics_date_)
        {
          ShowStatisticsPeriod(statistics_period_,
                               ShiftPeriod(statistics_period_, *statistics_date_, 1));
        }
      });
  ui->on_statistics_current_period([this]() { ShowStatisticsPeriod(statistics_period_, Today()); });
  ui->on_statistics_open_column([this](int index) { OnStatisticsColumnOpened(index); });
  ui->on_statistics_open_calendar_day([this](int index) { OnStatisticsCalendarDayOpened(index); });
  ui->on_statistics_clear_history([this]() { OnClearUsageHistory(); });
  ApplyThemeProperties(*main_window_, config_.theme);
  PopulateSettingsTab();

  if (config_.notification.enabled)
  {
    static_cast<void>(EnsureNotificationManagerInitialized());
  }

  // Initialize tray manager
  TrayManager::Callbacks tray_callbacks{
      .on_show_window =
          [this]()
      {
        spdlog::debug("Tray: Show window");
        ShowMainWindow();
      },
      .on_break_now =
          [this]()
      {
        spdlog::debug("Tray: Break now");
        OnBreakNow();
      },
      .on_skip_next_break =
          [this]()
      {
        spdlog::debug("Tray: Skip next break");
        OnSkipNextBreak();
      },
      .on_start_pause =
          [this]()
      {
        spdlog::debug("Tray: Start/Pause");
        const auto current_state = GetCurrentStateSnapshot();
        if (current_state == State::kRunning || current_state == State::kSnoozed)
        {
          OnPause();
        }
        else
        {
          OnStart();
        }
      },
      .on_timed_pause =
          [this](TimedPause length)
      {
        spdlog::debug("Tray: Timed pause {}", static_cast<int>(length));
        OnTimedPause(length);
      },
      .on_settings =
          [this]()
      {
        spdlog::debug("Tray: Settings");
        OnOpenSettings();
      },
      .on_quit =
          [this]()
      {
        spdlog::debug("Tray: Quit");
        OnQuit();
      }};

  tray_manager_ = std::make_unique<TrayManager>(
      std::move(tray_callbacks),
      options_.platform.tray_icon ? options_.platform.tray_icon() : nullptr);
  UpdateUI();

  spdlog::info("AppController initialized successfully");
  return true;
}

void AppController::LoadConfig()
{
  auto loaded = config_manager_->Load(config_path_);
  if (loaded)
  {
    config_ = std::move(*loaded);
    spdlog::info("Configuration loaded from {}", PathToUtf8(config_path_));

    const auto problems = config_manager_->Repair(config_);
    if (problems.empty())
    {
      return;
    }
    std::string fields;
    for (const auto& [message, field] : problems)
    {
      spdlog::warn("Configuration: using the default for {}: {}", field, message);
      fields += (fields.empty() ? "" : ", ") + field;
    }
    config_notice_ = std::format(
        "config.json has values that cannot be used. BlinkBreak uses the defaults instead of: {}.",
        fields);
  }
  else
  {
    config_ = ConfigManager::GetDefault();
    std::error_code ec;
    if (!std::filesystem::exists(config_path_, ec))
    {
      spdlog::info("Using default configuration");
      return;
    }
    spdlog::warn("Using default configuration: {}", loaded.error().message);
    config_notice_ = "config.json could not be read. BlinkBreak uses the default settings.";
  }

  // The next change in the settings tab writes config.json again.
  if (const auto error = ConfigManager::KeepBrokenCopy(config_path_))
  {
    spdlog::warn("Configuration: cannot keep a copy of the file: {}", error.message());
    return;
  }
  config_notice_ += " Your file was copied to config.json.broken.";
}

int AppController::Run()
{
  Start();

  // Run the event loop (keep running even if no windows are visible)
  slint::run_event_loop(slint::EventLoopMode::RunUntilQuit);

  Stop();
  return 0;
}

void AppController::Start()
{
  spdlog::info("Starting application");

  running_.store(true);
  if (options_.run_timer_thread)
  {
    timer_thread_ = std::thread(&AppController::TimerThreadFunc, this);
  }

  // Start idle detector if enabled
  if (idle_detector_)
  {
    idle_detector_->Start();
  }

  // Auto-start if configured
  if (config_.auto_start)
  {
    StartWithSavedPause();
  }

  spdlog::info("Application running...");

  // The tray owns its own window, so it does not wait for the main window's HWND.
  bool tray_visible = false;
  if (tray_manager_)
  {
    tray_visible = tray_manager_->Show() && tray_manager_->IsEnabled();
    if (!tray_visible && tray_manager_->IsEnabled())
    {
      spdlog::warn("Tray icon could not be shown");
    }
  }

  // start_minimized leaves only the tray icon. Without one, the window is the only way in.
  if (config_.start_minimized && tray_visible)
  {
    spdlog::info("Starting minimized to the tray");
  }
  else if (main_window_)
  {
    if (config_.start_minimized)
    {
      spdlog::info("Ignoring start_minimized: no tray icon to restore the window from");
    }
    (*main_window_)->show();
  }
}

void AppController::Stop()
{
  running_.store(false);

  if (idle_detector_)
  {
    idle_detector_->Stop();
  }

  if (timer_thread_.joinable())
  {
    timer_thread_.join();
  }
  PersistUsageHistory(true);
}

void AppController::ShowMainWindow()
{
  if (!main_window_weak_)
  {
    return;
  }

  auto ui_weak = *main_window_weak_;
  PostToUiThread(
      [ui_weak]() mutable
      {
        if (auto ui = ui_weak.lock())
        {
          (*ui)->show();
          (*ui)->window().set_minimized(false);
          (*ui)->window().request_redraw();

          slint::Timer::single_shot(std::chrono::milliseconds(50),
                                    [ui_weak]() mutable
                                    {
                                      if (auto ui_retry = ui_weak.lock())
                                      {
                                        (*ui_retry)->window().request_redraw();
                                      }
                                    });
        }
      });
}

void AppController::OnStart()
{
  spdlog::debug("OnStart called");
  if (StartTimers())
  {
    UpdateUI();
  }
}

void AppController::StartWithSavedPause()
{
  const auto pause_end = PauseToContinue(saved_state_, Now());
  StartTimers();
  if (pause_end)
  {
    spdlog::info("Going on with the pause from before the restart");
    PauseUntil(*pause_end);
    return;
  }
  UpdateUI();
}

bool AppController::StartTimers()
{
  // Hold scheduler_mutex_ across the transition and the scheduler call, so the timer thread
  // cannot start a break between them.
  bool started = false;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (GetCurrentStateSnapshot() == State::kPaused)
    {
      started = state_machine_->ProcessEvent(ResumeEvent{}).success;
      if (started)
      {
        scheduler_->Resume();
      }
    }
    else
    {
      started = state_machine_->ProcessEvent(StartEvent{}).success;
      if (started)
      {
        scheduler_->Start();
      }
    }
  }
  if (started)
  {
    // The user, or the end of a timed pause, ends every kind of pause. A leftover idle flag would
    // let the user's return from being idle end a later pause.
    std::lock_guard lock(mutex_);
    pause_until_.reset();
    is_paused_by_idle_ = false;
  }
  return started;
}

void AppController::OnPause()
{
  spdlog::debug("OnPause called");

  bool paused = false;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    paused = state_machine_->ProcessEvent(PauseEvent{}).success;
    if (paused)
    {
      scheduler_->Pause();
    }
  }
  if (!paused)
  {
    return;
  }

  UpdateUI();
}

void AppController::OnTimedPause(TimedPause length)
{
  const auto now = Now();
  auto until = now;
  switch (length)
  {
    case TimedPause::kThirtyMinutes:
      until += 30min;
      break;
    case TimedPause::kOneHour:
      until += 1h;
      break;
    case TimedPause::kUntilTomorrow:
      // Validate() has checked the time.
      until = NextLocalTime(
          now,
          ParseTimeOfDay(GetConfig().pause.tomorrow_starts_at).value_or(std::chrono::hours(6)));
      break;
  }
  PauseUntil(until);
}

void AppController::PauseUntil(std::chrono::system_clock::time_point end)
{
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (GetCurrentStateSnapshot() != State::kPaused)
    {
      if (!state_machine_->ProcessEvent(PauseEvent{}).success)
      {
        spdlog::debug("No timed pause: the timers do not run");
        return;
      }
      scheduler_->Pause();
    }
    std::lock_guard lock(mutex_);
    pause_until_ = end;
    is_paused_by_idle_ = false;
  }
  spdlog::info("Paused until {}", FormatLocalTime(end));
  UpdateUI();
}

void AppController::PersistSavedState()
{
  if (!running_.load())
  {
    // Before Start(), the saved pause is still waiting for StartWithSavedPause().
    return;
  }

  SavedState state;
  {
    std::lock_guard lock(mutex_);
    if (pause_until_)
    {
      state.pause_until = std::chrono::floor<std::chrono::seconds>(*pause_until_);
    }
  }
  if (state == saved_state_)
  {
    return;
  }

  // Also when saving fails: UpdateUI() would otherwise try it again ten times a second.
  saved_state_ = state;
  if (const auto error = WriteSavedState(saved_state_path_, state))
  {
    spdlog::warn("Saved state: cannot save {}: {}", PathToUtf8(saved_state_path_), error.message());
  }
}

void AppController::EndTimedPauseIfOver()
{
  {
    std::lock_guard lock(mutex_);
    if (!pause_until_ || Now() < *pause_until_)
    {
      return;
    }
    pause_until_.reset();
  }

  if (PausesForIdleNow())
  {
    spdlog::info("The timed pause is over, but the user is away");
    std::lock_guard lock(mutex_);
    is_paused_by_idle_ = true;
    return;
  }
  spdlog::info("The timed pause is over");
  StartTimers();
}

void AppController::OnSkip()
{
  spdlog::debug("OnSkip called");

  // Check the state under scheduler_mutex_, so the break cannot end on the timer thread between
  // the check and SkipBreak(), which would leave skip_in_progress_ set for the next break.
  std::lock_guard scheduler_lock(scheduler_mutex_);
  if (GetCurrentStateSnapshot() != State::kBreakActive)
  {
    return;
  }
  {
    std::lock_guard lock(mutex_);
    skip_in_progress_ = true;
  }
  // Runs the break end callback, which processes the SkipEvent.
  scheduler_->SkipBreak();
}

void AppController::OnSnooze()
{
  spdlog::debug("OnSnooze called");

  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (GetCurrentStateSnapshot() != State::kBreakActive)
    {
      return;
    }
    Duration snooze_duration = Duration::zero();
    {
      std::lock_guard lock(mutex_);
      snooze_duration = config_.overlay.snooze_duration;
    }
    scheduler_->SnoozeBreak();
    state_machine_->ProcessEvent(SnoozeEvent{snooze_duration});
  }
  if (overlay_manager_)
  {
    overlay_manager_->Hide();
  }
}

void AppController::OnReset()
{
  spdlog::debug("OnReset called");

  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    state_machine_->ProcessEvent(ResetEvent{});
    scheduler_->Reset();
  }
  if (overlay_manager_)
  {
    overlay_manager_->Hide();
  }
  {
    std::lock_guard lock(mutex_);
    pause_until_.reset();
    preview_until_.reset();
    is_paused_by_idle_ = false;
  }
  UpdateUI();
}

void AppController::OnBreakNow()
{
  spdlog::debug("OnBreakNow called");

  // Under scheduler_mutex_, so the timer thread cannot start a break between the check and the
  // call. The break start callback runs inside StartBreakNow(), on this thread.
  std::lock_guard scheduler_lock(scheduler_mutex_);
  const auto state = GetCurrentStateSnapshot();
  if (state != State::kRunning && state != State::kSnoozed)
  {
    return;
  }
  {
    std::lock_guard lock(mutex_);
    break_requested_ = true;
  }
  static_cast<void>(scheduler_->StartBreakNow(scheduler_->GetNextBreakType()));
  std::lock_guard lock(mutex_);
  break_requested_ = false;
}

void AppController::OnSkipNextBreak()
{
  spdlog::debug("OnSkipNextBreak called");

  int64_t toast_id = -1;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    const auto state = GetCurrentStateSnapshot();
    if ((state != State::kRunning && state != State::kSnoozed) || !GetConfig().overlay.allow_skip)
    {
      return;
    }
    const auto skipped = scheduler_->SkipNextBreak();
    if (!skipped)
    {
      return;
    }
    if (state == State::kSnoozed)
    {
      state_machine_->ProcessEvent(SkipEvent{});
    }

    std::lock_guard lock(mutex_);
    CountBreak(*skipped, false);
    toast_id = TakeToastLocked();
  }
  if (toast_id >= 0 && notification_manager_)
  {
    notification_manager_->Hide(toast_id);
  }
  UpdateUI();
}

void AppController::OnPostponeNextBreak()
{
  spdlog::debug("OnPostponeNextBreak called");

  int64_t toast_id = -1;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    const auto state = GetCurrentStateSnapshot();
    const OverlayConfig overlay = GetConfig().overlay;
    if ((state != State::kRunning && state != State::kSnoozed) || !overlay.allow_snooze ||
        !scheduler_->PostponeNextBreak(overlay.snooze_duration))
    {
      return;
    }
    std::lock_guard lock(mutex_);
    toast_id = TakeToastLocked();
  }
  if (toast_id >= 0 && notification_manager_)
  {
    notification_manager_->Hide(toast_id);
  }
  UpdateUI();
}

int64_t AppController::TakeToastLocked()
{
  pending_notification_action_.reset();
  pending_notification_break_.reset();
  return std::exchange(active_toast_id_, -1);
}

void AppController::OnPreviewBreak()
{
  spdlog::debug("OnPreviewBreak called");

  // scheduler_mutex_ keeps a break from starting before the preview is on its way to the event
  // loop, where the preview would then replace the break.
  std::lock_guard scheduler_lock(scheduler_mutex_);
  if (!overlay_manager_ || GetCurrentStateSnapshot() == State::kBreakActive)
  {
    return;
  }

  BreakInfo info{};
  {
    std::lock_guard lock(mutex_);
    const bool only_long = !config_.short_break.enabled && config_.long_break.enabled;
    info.type = only_long ? BreakType::kLong : BreakType::kShort;
    info.can_skip = config_.overlay.allow_skip;
    info.can_snooze = config_.overlay.allow_snooze;
    info.snooze_duration = config_.overlay.snooze_duration;
    preview_until_ = Now() + kPreviewLength;
  }
  info.duration = kPreviewLength;
  info.message = scheduler_->GetUpcomingMessage(info.type);
  overlay_manager_->ShowPreview(info);
}

void AppController::OnClosePreview()
{
  // Under scheduler_mutex_, so that Hide() cannot close a break that starts right now.
  std::lock_guard scheduler_lock(scheduler_mutex_);
  {
    std::lock_guard lock(mutex_);
    if (!preview_until_)
    {
      return;
    }
    preview_until_.reset();
  }
  overlay_manager_->Hide();
}

void AppController::OnOpenSettings()
{
  spdlog::debug("OnOpenSettings called");
  if (!main_window_)
  {
    return;
  }

  PopulateSettingsTab();
  (*main_window_)->set_current_tab(kSettingsTab);
  // The tray menu can open settings while the main window is hidden or minimized.
  ShowMainWindow();
}

void AppController::PopulateSettingsTab()
{
  if (!main_window_)
  {
    return;
  }

  AppConfig snapshot{};
  {
    std::lock_guard lock(mutex_);
    snapshot = config_;
  }

  // Setting these properties does not invoke settings-changed: the settings tab only reports
  // user input (switch toggles, and number fields on Enter or focus loss).
  const SettingsForm form = MakeSettingsForm(snapshot);
  auto& window = *main_window_;
  window->set_short_enabled(form.short_enabled);
  window->set_short_interval_minutes(slint::SharedString(form.short_interval_minutes));
  window->set_short_duration_seconds(slint::SharedString(form.short_duration_seconds));
  window->set_long_enabled(form.long_enabled);
  window->set_long_interval_minutes(slint::SharedString(form.long_interval_minutes));
  window->set_long_duration_minutes(slint::SharedString(form.long_duration_minutes));
  window->set_snooze_duration_minutes(slint::SharedString(form.snooze_duration_minutes));
  window->set_overlay_all_monitors(form.overlay_all_monitors);
  window->set_overlay_dimming(static_cast<float>(form.overlay_dimming_percent));
  window->set_overlay_allow_skip(form.overlay_allow_skip);
  window->set_overlay_allow_snooze(form.overlay_allow_snooze);
  window->set_sound_enabled(form.sound_enabled);
  window->set_sound_index(form.sound_index);
  window->set_start_minimized(form.start_minimized);
  window->set_auto_start(form.auto_start);
  window->set_tomorrow_starts_at(slint::SharedString(form.tomorrow_starts_at));
  window->set_statistics_enabled(form.statistics_enabled);
  window->set_settings_theme_follow_system(form.theme_follow_system);
  window->set_settings_theme_dark_mode(form.theme_dark_mode);
  window->set_notification_enabled(form.notification_enabled);
  window->set_notification_warning_seconds(slint::SharedString(form.notification_warning_seconds));
  window->set_notification_respect_dnd(form.notification_respect_dnd);
  window->set_notification_respect_fullscreen(form.notification_respect_fullscreen);
  window->set_notification_hold_during_calls(form.notification_hold_during_calls);
  window->set_idle_enabled(form.idle_enabled);
  window->set_idle_threshold_minutes(slint::SharedString(form.idle_threshold_minutes));
  window->set_idle_pause_on_idle(form.idle_pause_on_idle);
  window->set_idle_show_timer(form.idle_show_timer);
  window->set_idle_reset_short_on_idle(form.idle_reset_short_on_idle);
  window->set_idle_reset_short_threshold_minutes(
      slint::SharedString(form.idle_reset_short_threshold_minutes));
  window->set_idle_reset_long_on_idle(form.idle_reset_long_on_idle);
  window->set_idle_reset_long_threshold_minutes(
      slint::SharedString(form.idle_reset_long_threshold_minutes));
  // Windows keeps this setting, and Task Manager can change it while the app runs.
  window->set_start_with_windows(launch_at_login_ && launch_at_login_->IsEnabled());
  ClearSettingsErrors();
  ShowMessages(BreakType::kShort);
  ShowMessages(BreakType::kLong);
  ShowCallApps();
}

void AppController::ClearSettingsErrors()
{
  auto& window = *main_window_;
  window->set_validation_error(slint::SharedString(config_notice_));
  window->set_short_interval_error(slint::SharedString(""));
  window->set_short_duration_error(slint::SharedString(""));
  window->set_long_interval_error(slint::SharedString(""));
  window->set_long_duration_error(slint::SharedString(""));
  window->set_tomorrow_starts_at_error(slint::SharedString(""));
  window->set_snooze_duration_error(slint::SharedString(""));
  window->set_notification_warning_error(slint::SharedString(""));
  window->set_idle_threshold_error(slint::SharedString(""));
  window->set_idle_reset_short_error(slint::SharedString(""));
  window->set_idle_reset_long_error(slint::SharedString(""));
  window->set_start_with_windows_error(slint::SharedString(""));
}

void AppController::ShowSettingsError(const ConfigError& error)
{
  auto& window = *main_window_;
  const slint::SharedString message(error.message);
  if (error.field == "short_break.interval")
  {
    window->set_short_interval_error(message);
  }
  else if (error.field == "short_break.duration")
  {
    window->set_short_duration_error(message);
  }
  else if (error.field == "pause.tomorrow_starts_at")
  {
    window->set_tomorrow_starts_at_error(message);
  }
  else if (error.field == "long_break.interval")
  {
    window->set_long_interval_error(message);
  }
  else if (error.field == "long_break.duration")
  {
    window->set_long_duration_error(message);
  }
  else if (error.field == "overlay.snooze_duration")
  {
    window->set_snooze_duration_error(message);
  }
  else if (error.field == "notification.warning_time")
  {
    window->set_notification_warning_error(message);
  }
  else if (error.field == "idle.threshold")
  {
    window->set_idle_threshold_error(message);
  }
  else if (error.field == "idle.reset_short_threshold")
  {
    window->set_idle_reset_short_error(message);
  }
  else if (error.field == "idle.reset_long_threshold")
  {
    window->set_idle_reset_long_error(message);
  }
  else
  {
    window->set_validation_error(message);
  }
}

void AppController::OnStartWithWindowsChanged()
{
  if (!main_window_ || !launch_at_login_)
  {
    return;
  }

  auto& window = *main_window_;
  window->set_start_with_windows_error(slint::SharedString(""));
  if (!launch_at_login_->SetEnabled(window->get_start_with_windows()))
  {
    window->set_start_with_windows_error(
        slint::SharedString("Windows did not take the change. The log has the details."));
  }
  window->set_start_with_windows(launch_at_login_->IsEnabled());
}

void AppController::OnSaveSettings()
{
  if (!main_window_)
  {
    return;
  }

  ClearSettingsErrors();

  AppConfig current{};
  {
    std::lock_guard lock(mutex_);
    current = config_;
  }

  auto& window = *main_window_;
  const SettingsForm form{
      .short_enabled = window->get_short_enabled(),
      .short_interval_minutes = ToStdString(window->get_short_interval_minutes()),
      .short_duration_seconds = ToStdString(window->get_short_duration_seconds()),
      .long_enabled = window->get_long_enabled(),
      .long_interval_minutes = ToStdString(window->get_long_interval_minutes()),
      .long_duration_minutes = ToStdString(window->get_long_duration_minutes()),
      .snooze_duration_minutes = ToStdString(window->get_snooze_duration_minutes()),
      .overlay_all_monitors = window->get_overlay_all_monitors(),
      .overlay_dimming_percent = static_cast<int>(std::lround(window->get_overlay_dimming())),
      .overlay_allow_skip = window->get_overlay_allow_skip(),
      .overlay_allow_snooze = window->get_overlay_allow_snooze(),
      .sound_enabled = window->get_sound_enabled(),
      .sound_index = window->get_sound_index(),
      .theme_follow_system = window->get_settings_theme_follow_system(),
      .theme_dark_mode = window->get_settings_theme_dark_mode(),
      .notification_enabled = window->get_notification_enabled(),
      .notification_warning_seconds = ToStdString(window->get_notification_warning_seconds()),
      .notification_respect_dnd = window->get_notification_respect_dnd(),
      .notification_respect_fullscreen = window->get_notification_respect_fullscreen(),
      .notification_hold_during_calls = window->get_notification_hold_during_calls(),
      .idle_enabled = window->get_idle_enabled(),
      .idle_threshold_minutes = ToStdString(window->get_idle_threshold_minutes()),
      .idle_pause_on_idle = window->get_idle_pause_on_idle(),
      .idle_show_timer = window->get_idle_show_timer(),
      .idle_reset_short_on_idle = window->get_idle_reset_short_on_idle(),
      .idle_reset_short_threshold_minutes =
          ToStdString(window->get_idle_reset_short_threshold_minutes()),
      .idle_reset_long_on_idle = window->get_idle_reset_long_on_idle(),
      .idle_reset_long_threshold_minutes =
          ToStdString(window->get_idle_reset_long_threshold_minutes()),
      .start_minimized = window->get_start_minimized(),
      .auto_start = window->get_auto_start(),
      .tomorrow_starts_at = ToStdString(window->get_tomorrow_starts_at()),
      .statistics_enabled = window->get_statistics_enabled(),
  };

  auto applied = ApplySettingsForm(current, form);
  if (!applied)
  {
    for (const auto& error : applied.error())
    {
      ShowSettingsError(error);
    }
    return;
  }
  const auto errors = UpdateConfig(*applied);
  if (!errors.empty())
  {
    ShowSettingsError(errors[0]);
    return;
  }

  // Show what was saved: "06:00" for "6:00".
  if (applied->pause.tomorrow_starts_at != form.tomorrow_starts_at)
  {
    window->set_tomorrow_starts_at(slint::SharedString(applied->pause.tomorrow_starts_at));
  }
}

void AppController::WireMessageEditors()
{
  const auto type_of = [](bool long_breaks)
  { return long_breaks ? BreakType::kLong : BreakType::kShort; };

  auto& window = *main_window_;
  window->set_short_messages(short_messages_.shown);
  window->set_long_messages(long_messages_.shown);
  window->on_add_message(
      [this, type_of](bool long_breaks, const slint::SharedString& text)
      {
        const BreakType type = type_of(long_breaks);
        return ChangeMessages(type, AddMessage(SavedMessages(type), ToStdString(text)));
      });
  window->on_edit_message(
      [this, type_of](bool long_breaks, int index, const slint::SharedString& text)
      {
        const BreakType type = type_of(long_breaks);
        ChangeMessages(type, EditMessage(SavedMessages(type), static_cast<std::size_t>(index),
                                         ToStdString(text)));
      });
  window->on_remove_message(
      [this, type_of](bool long_breaks, int index)
      {
        const BreakType type = type_of(long_breaks);
        ChangeMessages(type, RemoveMessage(SavedMessages(type), static_cast<std::size_t>(index)));
      });
  window->on_restore_messages(
      [this, type_of](bool long_breaks)
      {
        const AppConfig defaults = ConfigManager::GetDefault();
        ChangeMessages(type_of(long_breaks),
                       long_breaks ? defaults.long_break.messages : defaults.short_break.messages);
      });
  window->on_undo_messages([this, type_of](bool long_breaks)
                           { UndoMessages(type_of(long_breaks)); });
}

AppController::MessageEditor& AppController::EditorOf(BreakType type)
{
  return type == BreakType::kLong ? long_messages_ : short_messages_;
}

MessageList AppController::SavedMessages(BreakType type) const
{
  std::lock_guard lock(mutex_);
  return type == BreakType::kLong ? config_.long_break.messages : config_.short_break.messages;
}

bool AppController::ChangeMessages(BreakType type,
                                   const std::expected<MessageList, std::string>& changed)
{
  constexpr std::size_t kMaxUndoSteps = 50;

  if (!changed)
  {
    ShowMessagesError(type, changed.error());
    return false;
  }
  if (MessageList before = SavedMessages(type); before != *changed)
  {
    if (!SaveMessages(type, *changed))
    {
      return false;
    }
    auto& undo = EditorOf(type).undo;
    undo.push_back(std::move(before));
    if (undo.size() > kMaxUndoSteps)
    {
      undo.pop_front();
    }
  }
  ShowMessages(type);
  return true;
}

void AppController::UndoMessages(BreakType type)
{
  auto& undo = EditorOf(type).undo;
  if (undo.empty() || !SaveMessages(type, undo.back()))
  {
    return;
  }
  undo.pop_back();
  ShowMessages(type);
}

bool AppController::SaveMessages(BreakType type, const MessageList& messages)
{
  AppConfig updated = GetConfig();
  (type == BreakType::kLong ? updated.long_break : updated.short_break).messages = messages;
  const auto errors = UpdateConfig(updated);
  if (!errors.empty())
  {
    ShowMessagesError(type, errors[0].message);
    return false;
  }
  return true;
}

void AppController::ShowMessages(BreakType type)
{
  const MessageList saved = SavedMessages(type);
  const MessageEditor& editor = EditorOf(type);
  auto& shown = *editor.shown;

  // Add and remove rows only where the lists differ: a field keeps the focus as long as its row
  // stays.
  const auto is_shown = [&](std::size_t row)
  { return ToStdString(shown.row_data(row).value_or("")) == saved[row]; };
  std::size_t first = 0;
  while (first < std::min(shown.row_count(), saved.size()) && is_shown(first))
  {
    ++first;
  }
  while (shown.row_count() > saved.size())
  {
    shown.erase(first);
  }
  for (; shown.row_count() < saved.size(); ++first)
  {
    shown.insert(first, slint::SharedString(saved[first]));
  }
  for (std::size_t row = 0; row < saved.size(); ++row)
  {
    if (!is_shown(row))
    {
      shown.set_row_data(row, slint::SharedString(saved[row]));
    }
  }

  auto& window = *main_window_;
  if (type == BreakType::kLong)
  {
    window->set_long_messages_can_undo(!editor.undo.empty());
  }
  else
  {
    window->set_short_messages_can_undo(!editor.undo.empty());
  }
  ShowMessagesError(type, "");
}

void AppController::ShowMessagesError(BreakType type, const std::string& error)
{
  auto& window = *main_window_;
  if (type == BreakType::kLong)
  {
    window->set_long_messages_error(slint::SharedString(error));
  }
  else
  {
    window->set_short_messages_error(slint::SharedString(error));
  }
}

void AppController::ShowCallApps()
{
  const auto apps = call_detector_ ? call_detector_->GetApps() : std::vector<platform::DeviceApp>{};
  const auto ignored = GetConfig().notification.calls_ignored_apps;

  const auto add = [this](const std::string& id)
  {
    if (std::ranges::none_of(call_app_ids_,
                             [&](const std::string& known) { return IsSameApp(known, id); }))
    {
      call_app_ids_.push_back(id);
    }
  };
  std::ranges::for_each(apps, add, &platform::DeviceApp::id);
  std::ranges::for_each(ignored, add);
  // By name, so that the switches do not change places when an app is used.
  std::ranges::sort(call_app_ids_, {},
                    [](const std::string& id) { return ToLowerCase(AppLabel(id)); });

  ShowRows(*call_apps_model_, call_app_ids_,
           [&](const std::string& id)
           {
             const auto is_this_app = [&](const std::string& other)
             { return IsSameApp(other, id); };
             CallApp row{};
             row.name = slint::SharedString(AppLabel(id));
             row.ignored = std::ranges::any_of(ignored, is_this_app);
             row.in_use = std::ranges::any_of(apps, [&](const platform::DeviceApp& app)
                                              { return app.in_use && is_this_app(app.id); });
             return row;
           });
}

void AppController::OnCallAppToggled(int row)
{
  const auto index = static_cast<std::size_t>(row);
  const auto shown = call_apps_model_->row_data(index);
  if (!shown || index >= call_app_ids_.size())
  {
    return;
  }

  const std::string& id = call_app_ids_[index];
  AppConfig updated = GetConfig();
  auto& ignored = updated.notification.calls_ignored_apps;
  std::erase_if(ignored, [&](const std::string& other) { return IsSameApp(other, id); });
  if (shown->ignored)
  {
    ignored.push_back(id);
  }
  (*main_window_)->set_validation_error(slint::SharedString(config_notice_));
  if (const auto errors = UpdateConfig(updated); !errors.empty())
  {
    ShowSettingsError(errors[0]);
  }
  ShowCallApps();
}

void AppController::OnPreviewSound()
{
  if (!main_window_ || !sound_player_)
  {
    return;
  }
  if (const BreakSound* const sound = BreakSoundAt((*main_window_)->get_sound_index()))
  {
    static_cast<void>(sound_player_->Play(sound->id));
  }
}

std::vector<ConfigError> AppController::UpdateConfig(const AppConfig& updated)
{
  auto errors = config_manager_->Validate(updated);
  if (!errors.empty())
  {
    return errors;
  }

  // A number field commits again when it loses focus after Enter, and tabbing through a field
  // without editing it commits too. Neither should rewrite config.json or touch the timers.
  if (updated == GetConfig())
  {
    return {};
  }

  auto save_result = config_manager_->Save(updated, config_path_);
  if (!save_result)
  {
    // No settings field has this name, so the settings tab shows it below the form.
    return {ConfigError{.message = save_result.error().message, .field = "save"}};
  }
  // The file is whole again.
  if (!config_notice_.empty())
  {
    config_notice_.clear();
    ClearSettingsErrors();
  }

  ApplyConfig(updated);
  return {};
}

void AppController::ApplyConfig(const AppConfig& updated)
{
  {
    std::lock_guard lock(mutex_);
    config_ = updated;
  }

  spdlog::info(
      "Updated notification config: enabled={}, warning_time={}s, respect_dnd={}, "
      "respect_fullscreen={}",
      updated.notification.enabled, updated.notification.warning_time.count(),
      updated.notification.respect_dnd, updated.notification.respect_fullscreen);

  EnsureDndDetectorState(updated.notification.respect_dnd ||
                         updated.notification.respect_fullscreen);
  if (call_detector_)
  {
    call_detector_->SetIgnoredApps(updated.notification.calls_ignored_apps);
  }
  EnsureCallDetectorState(updated.notification.hold_during_calls);
  if (updated.notification.enabled)
  {
    static_cast<void>(EnsureNotificationManagerInitialized());
  }
  if (!updated.notification.enabled && notification_manager_)
  {
    int64_t toast_id = -1;
    {
      std::lock_guard lock(mutex_);
      toast_id = active_toast_id_;
      active_toast_id_ = -1;
    }
    if (toast_id >= 0)
    {
      notification_manager_->Hide(toast_id);
    }
  }

  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    scheduler_->UpdateConfig(updated.short_break, updated.long_break, updated.overlay);
    SetWarningCallback(updated.notification);
  }

  if (overlay_manager_)
  {
    overlay_manager_->UpdateOpacity(updated.overlay.opacity);
    overlay_manager_->UpdateActions(updated.overlay.allow_skip, updated.overlay.allow_snooze);
    overlay_manager_->SetShowOnAllMonitors(updated.overlay.show_on_all_monitors);
  }

  ApplyThemeToMainWindow();

  if (updated.idle.enabled)
  {
    if (!idle_detector_)
    {
      idle_detector_ = CreateIdleDetector();
    }
    if (idle_detector_)
    {
      idle_detector_->SetIdleThreshold(
          std::chrono::duration_cast<std::chrono::seconds>(updated.idle.threshold));
      if (!idle_detector_->IsRunning())
      {
        idle_detector_->Start();
      }
      spdlog::info(
          "Idle detection updated: threshold={}s, pause={}, reset_short={}, reset_long={}, "
          "show_timer={}",
          updated.idle.threshold.count(), updated.idle.pause_on_idle,
          updated.idle.reset_short_on_idle, updated.idle.reset_long_on_idle,
          updated.idle.show_timer);
    }
  }
  else if (idle_detector_ && idle_detector_->IsRunning())
  {
    idle_detector_->Stop();
    spdlog::info("Idle detection disabled");
  }

  UpdateUI();
}

void AppController::OnQuit()
{
  spdlog::info("Quit requested");

  running_.store(false);

  // Stop idle detector
  if (idle_detector_)
  {
    idle_detector_->Stop();
  }

  if (main_window_weak_)
  {
    auto ui_weak = *main_window_weak_;
    PostToUiThread(
        [ui_weak]() mutable
        {
          if (auto ui = ui_weak.lock())
          {
            (*ui)->hide();
          }
        });
  }

  if (tray_manager_)
  {
    tray_manager_->Hide();
  }
  if (overlay_manager_)
  {
    overlay_manager_->Hide();
  }

  slint::quit_event_loop();
}

std::string AppController::GetTimeRemainingString() const
{
  std::lock_guard lock(mutex_);
  return time_until_short_;
}

std::string AppController::GetTimeUntilShortBreakString() const
{
  std::lock_guard lock(mutex_);
  return time_until_short_;
}

std::string AppController::GetTimeUntilLongBreakString() const
{
  std::lock_guard lock(mutex_);
  return time_until_long_;
}

std::string AppController::GetTrackedTimeString() const
{
  std::lock_guard lock(mutex_);
  return tracked_time_;
}

float AppController::GetShortProgress() const
{
  std::lock_guard lock(mutex_);
  return short_progress_;
}

float AppController::GetLongProgress() const
{
  std::lock_guard lock(mutex_);
  return long_progress_;
}

int AppController::GetShortBreakCount() const
{
  std::lock_guard lock(mutex_);
  return short_break_count_;
}

int AppController::GetLongBreakCount() const
{
  std::lock_guard lock(mutex_);
  return long_break_count_;
}

int AppController::GetShortSkippedCount() const
{
  std::lock_guard lock(mutex_);
  return short_skipped_count_;
}

int AppController::GetLongSkippedCount() const
{
  std::lock_guard lock(mutex_);
  return long_skipped_count_;
}

std::string AppController::GetStatusText() const
{
  std::lock_guard lock(mutex_);
  return StatusTextLocked();
}

std::string AppController::StatusTextLocked() const
{
  if (held_break_ && (current_state_ == State::kRunning || current_state_ == State::kSnoozed))
  {
    return std::string(BreakTypeToString(*held_break_)) + " break after the call";
  }
  switch (current_state_)
  {
    case State::kIdle:
      return "Not started";
    case State::kSnoozed:
      return "Snoozed";
    case State::kBreakActive:
      return "Break active";
    case State::kPaused:
      if (pause_until_)
      {
        return "Paused until " + FormatLocalTime(*pause_until_);
      }
      if (!is_paused_by_idle_)
      {
        return "Paused";
      }
      break;
    case State::kRunning:
      break;
  }

  if (reset_short_on_idle_triggered_ && reset_long_on_idle_triggered_)
  {
    return "Idle - Breaks reset";
  }
  if (reset_short_on_idle_triggered_)
  {
    return "Idle - Short break reset";
  }
  if (reset_long_on_idle_triggered_)
  {
    return "Idle - Long break reset";
  }
  return current_state_ == State::kPaused ? "Idle - Paused" : "Running";
}

std::string AppController::CountdownCaptionLocked() const
{
  if (current_state_ == State::kBreakActive)
  {
    return "Break ends in";
  }
  if (held_break_ || (current_state_ != State::kRunning && current_state_ != State::kSnoozed))
  {
    return StatusTextLocked();
  }
  if (!config_.short_break.enabled && !config_.long_break.enabled)
  {
    return "Breaks are off";
  }
  return std::string(BreakTypeToString(scheduler_->GetNextBreakType())) + " break in";
}

void AppController::RecordPastBreakLocked(BreakType type, std::chrono::system_clock::time_point at,
                                          bool taken)
{
  if (type == BreakType::kLong)
  {
    cycle_breaks_.clear();
  }
  else if (config_.long_break.enabled)
  {
    cycle_breaks_.push_back(
        {.at = at,
         .elapsed = scheduler_->GetLongIntervalTotal() - scheduler_->GetLongIntervalRemaining(),
         .taken = taken});
  }
}

void AppController::UpdateTimelineLocked()
{
  const bool short_on = config_.short_break.enabled;
  const bool long_on = config_.long_break.enabled;
  const Duration short_left = scheduler_->GetShortIntervalRemaining();
  const Duration long_left = scheduler_->GetLongIntervalRemaining();
  const Duration elapsed = long_on ? scheduler_->GetLongIntervalTotal() - long_left
                                   : scheduler_->GetShortIntervalTotal() - short_left;
  // The long interval started over without a long break, for example after a new interval.
  if (!cycle_breaks_.empty() && cycle_breaks_.back().elapsed > elapsed)
  {
    cycle_breaks_.clear();
  }

  BreakTimeline timeline =
      BuildBreakTimeline({.now = Now(),
                          .short_left = short_on ? std::optional(short_left) : std::nullopt,
                          .long_left = long_on ? std::optional(long_left) : std::nullopt,
                          .short_interval = config_.short_break.interval,
                          .short_duration = config_.short_break.duration,
                          .elapsed = elapsed,
                          .past = cycle_breaks_});
  KeepSteadyTimes(timeline_, timeline);
  timeline_ = std::move(timeline);
}

State AppController::GetCurrentStateSnapshot() const
{
  std::lock_guard lock(mutex_);
  return current_state_;
}

State AppController::GetState() const
{
  return GetCurrentStateSnapshot();
}

AppConfig AppController::GetConfig() const
{
  std::lock_guard lock(mutex_);
  return config_;
}

bool AppController::IsPausedByIdle() const
{
  std::lock_guard lock(mutex_);
  return is_paused_by_idle_;
}

bool AppController::IsPreviewingBreak() const
{
  std::lock_guard lock(mutex_);
  return preview_until_.has_value();
}

std::optional<std::chrono::system_clock::time_point> AppController::GetPauseEnd() const
{
  std::lock_guard lock(mutex_);
  return pause_until_;
}

std::optional<Duration> AppController::GetTimeUntilNextBreak() const
{
  std::lock_guard scheduler_lock(scheduler_mutex_);
  return scheduler_ ? scheduler_->GetTimeUntilNextBreak() : std::nullopt;
}

BreakType AppController::GetNextBreakType() const
{
  std::lock_guard scheduler_lock(scheduler_mutex_);
  return scheduler_ ? scheduler_->GetNextBreakType() : BreakType::kShort;
}

int AppController::GetShortIdleSkippedCount() const
{
  std::lock_guard lock(mutex_);
  return short_idle_skipped_count_;
}

int AppController::GetLongIdleSkippedCount() const
{
  std::lock_guard lock(mutex_);
  return long_idle_skipped_count_;
}

int AppController::GetSuppressedBreakCount() const
{
  std::lock_guard lock(mutex_);
  return suppressed_break_count_;
}

UsageHistory AppController::GetUsageHistory() const
{
  std::lock_guard lock(mutex_);
  return usage_history_;
}

std::chrono::system_clock::time_point AppController::Now() const
{
  return options_.now ? options_.now() : std::chrono::system_clock::now();
}

std::chrono::year_month_day AppController::Today() const
{
  return options_.today ? options_.today() : LocalToday();
}

void AppController::PersistUsageHistory(bool final_save)
{
  // Breaks are saved at once, screen time every save interval, so a crash loses little of it.
  const auto now = std::chrono::steady_clock::now();
  std::string json;
  {
    std::lock_guard lock(mutex_);
    const bool time_due =
        usage_time_unsaved_ > DurationMs::zero() &&
        (final_save || now - usage_saved_at_ >= options_.statistics_save_interval);
    if ((!usage_save_due_ && !time_due) || statistics_path_.empty())
    {
      return;
    }
    json = usage_history_.ToJson();
    usage_save_due_ = false;
    usage_time_unsaved_ = DurationMs::zero();
    usage_saved_at_ = now;
  }

  if (const auto error = SaveUsageHistory(statistics_path_, json))
  {
    // Once per run of failures, so a read-only folder does not fill the log every minute.
    if (!usage_save_failing_)
    {
      spdlog::warn("Statistics: cannot save {}: {}", PathToUtf8(statistics_path_), error.message());
    }
    usage_save_failing_ = true;
    return;
  }
  usage_save_failing_ = false;
}

void AppController::TimerThreadFunc()
{
  spdlog::debug("Timer thread started");

  auto last_time = std::chrono::steady_clock::now();
  constexpr auto kTickInterval = 100ms;

  while (running_.load())
  {
    auto now = std::chrono::steady_clock::now();
    auto delta = std::chrono::duration_cast<DurationMs>(now - last_time);
    last_time = now;

    if (delta >= kSleepGap)
    {
      TickAfterSleep(delta);
    }
    else
    {
      Tick(delta);
    }

    std::this_thread::sleep_for(kTickInterval);
  }

  spdlog::debug("Timer thread stopped");
}

void AppController::Tick(DurationMs elapsed)
{
  bool should_track = false;
  bool previewing = false;
  ShownTimes times;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    times.in_call = IsInCall();
    if (times.in_call)
    {
      scheduler_->HoldBreaks();
    }
    else
    {
      scheduler_->ReleaseBreaks(kDelayAfterCall);
    }
    scheduler_->Update(elapsed);
    should_track = scheduler_->IsRunning();
    times.short_left = scheduler_->GetShortIntervalRemaining();
    times.long_left = scheduler_->GetLongIntervalRemaining();
    times.break_left = scheduler_->GetTimeUntilBreakEnds();
    times.held_break = scheduler_->GetHeldBreak();
  }
  {
    std::lock_guard lock(mutex_);
    previewing = preview_until_.has_value();
    if (should_track)
    {
      tracked_duration_ms_ += elapsed;
      tracked_duration_ = std::chrono::duration_cast<Duration>(tracked_duration_ms_);
      tracked_time_ = FormatDuration(tracked_duration_);
    }
    if (should_track && config_.statistics.enabled)
    {
      const auto today = Today();
      usage_history_.AddTrackedTime(today, elapsed);
      usage_time_unsaved_ += elapsed;
      // The Statistics tab shows whole minutes.
      if (const auto minutes = usage_history_.Day(today).tracked_seconds / 60;
          minutes != usage_tracked_minutes_)
      {
        usage_tracked_minutes_ = minutes;
        ++usage_revision_;
      }
    }
  }
  PersistUsageHistory(false);

  // Waking the event loop costs Windows far more time than the update itself, so not on every tick.
  // A preview counts down by the wall clock.
  since_ui_update_ += elapsed;
  if (previewing || times != shown_times_ || since_ui_update_ >= kUiUpdateInterval)
  {
    shown_times_ = times;
    since_ui_update_ = DurationMs::zero();
    PostToUiThread([this]() { UpdateUI(); });
  }
}

void AppController::TickAfterSleep(DurationMs away)
{
  spdlog::info("No tick for {}s, so the PC slept: the time does not count as screen time",
               std::chrono::duration_cast<std::chrono::seconds>(away).count());
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (scheduler_->IsBreakActive())
    {
      {
        std::lock_guard lock(mutex_);
        waking_up_ = true;
      }
      scheduler_->Update(away);
      std::lock_guard lock(mutex_);
      waking_up_ = false;
    }
    else
    {
      std::lock_guard lock(mutex_);
      if (config_.idle.enabled)
      {
        ApplyIdleResets(away);
      }
    }
  }
  PersistUsageHistory(false);
  PostToUiThread([this]() { UpdateUI(); });
}

void AppController::ApplyIdleResets(std::chrono::milliseconds idle)
{
  // While the user has paused the breaks or not started them, resting is not one of our breaks.
  // The timers are reset all the same, because the eyes did rest.
  const bool counts =
      current_state_ != State::kIdle && (current_state_ != State::kPaused || is_paused_by_idle_);
  // Nobody looks at the screen of a locked PC, so a lock as long as the break is one. A break that
  // is shown or snoozed counts by itself when it ends.
  const bool break_is_due =
      current_state_ == State::kBreakActive || current_state_ == State::kSnoozed;
  const auto apply = [&](BreakType type, bool enabled, Duration threshold, bool& triggered)
  {
    const BreakConfig& config =
        type == BreakType::kShort ? config_.short_break : config_.long_break;
    const bool rested_locked = config.enabled && !break_is_due && locked_time_ >= config.duration;
    if (!enabled || (idle < threshold && !rested_locked))
    {
      // Also after TickAfterSleep(), when the detector may never report the user as idle. While the
      // PC is locked, the user is still away from what was counted.
      triggered = triggered && enabled && locked_time_ > 0ms;
      return;
    }
    if (triggered)
    {
      return;
    }
    triggered = true;
    spdlog::info("{} break reset: idle for {}s, the threshold is {}s, locked for {}s",
                 BreakTypeToString(type),
                 std::chrono::duration_cast<std::chrono::seconds>(idle).count(), threshold.count(),
                 std::chrono::duration_cast<std::chrono::seconds>(locked_time_).count());
    const bool is_short = type == BreakType::kShort;
    if (counts)
    {
      RecordPastBreakLocked(type, Now() - idle, true);
    }
    if (is_short)
    {
      scheduler_->ResetShortTimer();
    }
    else
    {
      scheduler_->ResetLongTimer();
    }
    if (!counts)
    {
      return;
    }
    ++(is_short ? short_break_count_ : long_break_count_);
    ++(is_short ? short_idle_skipped_count_ : long_idle_skipped_count_);
    if (config_.statistics.enabled)
    {
      usage_history_.RecordIdleBreak(Today(), type);
      usage_save_due_ = true;
      ++usage_revision_;
    }
  };

  apply(BreakType::kShort, config_.idle.reset_short_on_idle, config_.idle.reset_short_threshold,
        reset_short_on_idle_triggered_);
  apply(BreakType::kLong, config_.idle.reset_long_on_idle, config_.idle.reset_long_threshold,
        reset_long_on_idle_triggered_);
}

void AppController::CountBreak(BreakType type, bool taken)
{
  const bool is_short = type == BreakType::kShort;
  if (taken)
  {
    ++(is_short ? short_break_count_ : long_break_count_);
  }
  else
  {
    ++(is_short ? short_skipped_count_ : long_skipped_count_);
  }
  if (config_.statistics.enabled)
  {
    usage_history_.RecordBreak(Today(), type, taken);
    usage_save_due_ = true;
    ++usage_revision_;
  }
}

std::unique_ptr<platform::IIdleDetector> AppController::CreateIdleDetector()
{
  auto detector = CreateWith(options_.platform.idle_detector, &platform::CreateIdleDetector);
  if (detector)
  {
    // The detector calls these on its polling thread; the handlers touch the tray.
    detector->SetOnIdle([this]() { PostToUiThread([this] { OnUserIdle(); }); });
    detector->SetOnActive([this]() { PostToUiThread([this] { OnUserActive(); }); });
  }
  return detector;
}

void AppController::SetWarningCallback(const NotificationConfig& notification)
{
  const auto warning_time = notification.enabled ? notification.warning_time : Duration::zero();
  // Runs on the timer thread. UpdateUI() refreshes the tray tooltip on every tick, so the
  // warning only posts the toast.
  scheduler_->SetOnWarning(
      [this](BreakType type, Duration time_until)
      {
        spdlog::info("Warning: {} break in {}s", BreakTypeToString(type), time_until.count());
        PostToUiThread([this, type, time_until]() { ShowPreBreakNotification(type, time_until); });
      },
      warning_time);
}

void AppController::UpdateUI()
{
  EndTimedPauseIfOver();
  // Here rather than where the pause changes, so that no way to end it can be forgotten.
  PersistSavedState();

  std::string time_until_short;
  std::string time_until_long;
  std::string status_text;
  std::string caption;
  BreakTimeline timeline;
  bool show_break_times = false;
  Duration postpone_by{};
  bool postpone_allowed = false;
  bool short_breaks_off = false;
  bool long_breaks_off = false;
  bool statistics_off = false;
  DailyUsage today_usage;
  bool is_running = false;
  bool can_break_now = false;
  bool show_idle_timer = false;
  std::string idle_time = "00:00";
  bool overlay_active = false;
  std::string overlay_time_remaining;
  std::string break_time_left;
  TrayStatus tray_status;

  {
    std::scoped_lock lock(scheduler_mutex_, mutex_);

    // Also while the timers are paused, so that a changed interval shows at once. During a break
    // the last values stay: its timers start again when it ends.
    if (!scheduler_->IsBreakActive())
    {
      const auto short_left = scheduler_->GetShortIntervalRemaining();
      const auto long_left = scheduler_->GetLongIntervalRemaining();
      time_until_short_ = FormatDuration(short_left);
      time_until_long_ = FormatDuration(long_left);
      short_progress_ = Progress(short_left, scheduler_->GetShortIntervalTotal());
      long_progress_ = Progress(long_left, scheduler_->GetLongIntervalTotal());
    }

    const bool break_active = scheduler_->IsBreakActive();

    if (break_active)
    {
      auto break_remaining = scheduler_->GetTimeUntilBreakEnds();
      if (break_remaining)
      {
        overlay_time_remaining = FormatDuration(*break_remaining);
        break_time_left = overlay_time_remaining;
        overlay_active = true;
      }
    }
    else if (preview_until_)
    {
      // Rounded up, so that the countdown begins with the full length.
      const auto left = std::chrono::ceil<Duration>(*preview_until_ - Now());
      if (left > Duration::zero())
      {
        overlay_time_remaining = FormatDuration(left);
        overlay_active = true;
      }
      else
      {
        preview_until_.reset();
      }
    }

    // Under the locks, so that a break which starts right after them is not hidden again.
    if (!overlay_active && overlay_manager_ && overlay_manager_->IsVisible())
    {
      overlay_manager_->Hide();
    }

    // Get current idle time for display and reset-on-idle check
    std::chrono::milliseconds curr_idle{0};
    if (idle_detector_ && idle_detector_->IsRunning())
    {
      // Someone who only listens gives no input, but looks at the screen all the same.
      idle_detector_->SetUserPresent(IsInCall());
      // Before the idle time, which depends on the lock: after a sleep this finds out about it.
      locked_time_ = idle_detector_->GetLockedTime();
      curr_idle = idle_detector_->GetIdleTime();
    }
    else
    {
      locked_time_ = 0ms;
    }

    if (config_.idle.show_timer)
    {
      auto idle_sec = std::chrono::duration_cast<std::chrono::seconds>(curr_idle);
      idle_time_ = FormatDuration(std::chrono::duration_cast<Duration>(idle_sec));
      show_idle_timer_ = true;
    }
    else
    {
      show_idle_timer_ = false;
    }

    ApplyIdleResets(curr_idle);
    held_break_ = scheduler_->GetHeldBreak();
    if (!break_active)
    {
      UpdateTimelineLocked();
    }
    timeline = timeline_;
    // Nobody knows when a pause or a call ends, so the breaks after it have no time.
    show_break_times = !held_break_ && (current_state_ == State::kRunning ||
                                        current_state_ == State::kSnoozed || break_active);
    caption = CountdownCaptionLocked();
    postpone_by = config_.overlay.snooze_duration;
    postpone_allowed = config_.overlay.allow_snooze;

    time_until_short = time_until_short_;
    time_until_long = time_until_long_;
    status_text = StatusTextLocked();
    short_breaks_off = !config_.short_break.enabled;
    long_breaks_off = !config_.long_break.enabled;
    statistics_off = !config_.statistics.enabled;
    today_usage = usage_history_.Day(Today());
    is_running = is_running_;
    can_break_now = current_state_ == State::kRunning || current_state_ == State::kSnoozed;

    tray_status.state = current_state_;
    if (!held_break_)
    {
      tray_status.time_until_break = scheduler_->GetTimeUntilNextBreak();
    }
    tray_status.next_break = scheduler_->GetNextBreakType();
    const bool all_breaks_off = short_breaks_off && long_breaks_off;
    tray_status.text = can_break_now && all_breaks_off ? "Breaks are off" : status_text;
    tray_status.can_break_now = can_break_now && !all_breaks_off;
    tray_status.allow_skip = config_.overlay.allow_skip;
    tray_status.tomorrow_starts_at = config_.pause.tomorrow_starts_at;

    show_idle_timer = show_idle_timer_;
    idle_time = idle_time_;
  }

  // Outside the locks: the tray calls into the shell.
  if (tray_manager_)
  {
    tray_manager_->Update(tray_status);
  }

  if (overlay_manager_ && overlay_active)
  {
    overlay_manager_->UpdateTimeRemaining(overlay_time_remaining);
  }

  if (!main_window_)
  {
    return;
  }

  auto& ui = *main_window_;
  ui->set_time_until_short(slint::SharedString(time_until_short));
  ui->set_time_until_long(slint::SharedString(time_until_long));
  ui->set_status_text(slint::SharedString(status_text));
  ui->set_countdown_caption(slint::SharedString(caption));
  ui->set_break_time_left(slint::SharedString(break_time_left));
  const auto now = Now();
  ui->set_clock(slint::SharedString(FormatLocalTime(now)));
  ShowRows(*cycle_steps_model_, timeline.steps, [show_break_times](const TimelineStep& step)
           { return ToCycleStep(step, show_break_times); });
  ui->set_cycle_hidden_breaks(timeline.hidden_breaks);
  if (!timeline.steps.empty())
  {
    ui->set_long_break_wait(slint::SharedString(
        WaitText(std::chrono::duration_cast<Duration>(timeline.steps.back().at - now))));
  }
  ui->set_postpone_label(slint::SharedString(PostponeLabel(postpone_by)));
  ui->set_postpone_allowed(postpone_allowed);
  ui->set_short_breaks_off(short_breaks_off);
  ui->set_long_breaks_off(long_breaks_off);
  ui->set_statistics_off(statistics_off);
  ui->set_today_breaks_taken(today_usage.BreaksTaken());
  ui->set_today_breaks_skipped(today_usage.BreaksSkipped());
  ui->set_today_tracked_time(slint::SharedString(FormatTrackedTime(today_usage.tracked_seconds)));
  ui->set_is_running(is_running);
  ui->set_can_break_now(can_break_now);
  ui->set_next_break_long(tray_status.next_break == BreakType::kLong);
  ui->set_show_idle_timer(show_idle_timer);
  ui->set_idle_time(slint::SharedString(idle_time));

  UpdateStatisticsView();
  if (ui->get_current_tab() == kSettingsTab)
  {
    ShowCallApps();
  }
}

void AppController::UpdateStatisticsView()
{
  PeriodReport report;
  std::string all_time;
  std::chrono::year_month_day today{};
  bool has_history = false;
  {
    std::lock_guard lock(mutex_);
    today = Today();
    if (shown_usage_revision_ == usage_revision_ && shown_usage_day_ == today)
    {
      return;
    }
    shown_usage_revision_ = usage_revision_;
    shown_usage_day_ = today;
    report = BuildPeriodReport(usage_history_, statistics_period_, statistics_date_.value_or(today),
                               today);
    all_time = AllTimeSummary(usage_history_, today);
    const auto first_day = usage_history_.FirstDay();
    has_history = first_day.has_value();
    statistics_can_go_back_ = first_day && *first_day < report.first;
  }

  if (!main_window_ || !statistics_columns_model_)
  {
    return;
  }
  auto& ui = *main_window_;
  ShowRows(*statistics_columns_model_, report.columns, ToStatisticsColumn);
  ShowRows(*statistics_calendar_model_, report.calendar.days, ToStatisticsCalendarDay);
  ShowRows(*statistics_months_model_, report.calendar.months, ToStatisticsCalendarMonth);
  ui->set_statistics_summary(
      ToStatisticsSummary(report, today, statistics_can_go_back_, has_history));
  ui->set_statistics_all_time(slint::SharedString(all_time));
}

void AppController::ShowStatisticsPeriod(UsagePeriod period, std::chrono::year_month_day date)
{
  const auto start = PeriodStart(period, date);
  statistics_period_ = period;
  if (start >= PeriodStart(period, Today()))
  {
    statistics_date_.reset();
  }
  else
  {
    statistics_date_ = start;
  }
  {
    std::lock_guard lock(mutex_);
    shown_usage_revision_.reset();
  }
  UpdateStatisticsView();
}

void AppController::OnStatisticsColumnOpened(int index)
{
  const auto date = statistics_date_.value_or(Today());
  if (statistics_period_ == UsagePeriod::kYear && index >= 0 && index < 12)
  {
    ShowStatisticsPeriod(UsagePeriod::kMonth,
                         date.year() / std::chrono::month{static_cast<unsigned>(index) + 1} / 1);
    return;
  }
  if (statistics_period_ == UsagePeriod::kMonth && index >= 0)
  {
    const auto first = PeriodStart(UsagePeriod::kMonth, date);
    const std::chrono::year_month_day day{std::chrono::sys_days{first} + std::chrono::days{index}};
    if (day.month() == first.month())
    {
      ShowStatisticsPeriod(UsagePeriod::kWeek, day);
    }
  }
}

void AppController::OnStatisticsCalendarDayOpened(int index)
{
  if (statistics_period_ != UsagePeriod::kYear || index < 0)
  {
    return;
  }
  const auto year = statistics_date_.value_or(Today()).year();
  const auto grid_first = PeriodStart(UsagePeriod::kWeek, year / std::chrono::January / 1);
  const std::chrono::year_month_day day{std::chrono::sys_days{grid_first} +
                                        std::chrono::days{index}};
  if (day.year() == year)
  {
    ShowStatisticsPeriod(UsagePeriod::kWeek, day);
  }
}

void AppController::OnClearUsageHistory()
{
  {
    std::lock_guard lock(mutex_);
    usage_history_ = UsageHistory{};
    usage_save_due_ = true;
    usage_time_unsaved_ = DurationMs::zero();
    usage_tracked_minutes_ = 0;
    ++usage_revision_;
  }
  spdlog::info("Statistics: the history was cleared");
  statistics_date_.reset();
  UpdateUI();
}

std::string AppController::FormatDuration(Duration duration)
{
  auto total_seconds = duration.count();
  auto seconds = total_seconds % 60;
  auto minutes = (total_seconds % 3600) / 60;
  auto hours = (total_seconds % 86400) / 3600;
  auto days = total_seconds / 86400;

  if (total_seconds < 3600)
  {
    return std::format("{:02}:{:02}", minutes, seconds);
  }
  if (total_seconds < 86400)
  {
    return std::format("{:02}:{:02}:{:02}", hours, minutes, seconds);
  }
  return std::format("{}:{:02}:{:02}:{:02}", days, hours, minutes, seconds);
}

bool AppController::PausesForIdleNow() const
{
  {
    std::lock_guard lock(mutex_);
    if (!config_.idle.pause_on_idle)
    {
      return false;
    }
  }
  return idle_detector_ && idle_detector_->IsRunning() && idle_detector_->IsIdle();
}

void AppController::PauseForIdle()
{
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (GetCurrentStateSnapshot() != State::kRunning ||
        !state_machine_->ProcessEvent(UserIdleEvent{}).success)
    {
      return;
    }
    spdlog::info("Pausing due to idle");
    scheduler_->Pause();
    std::lock_guard lock(mutex_);
    is_paused_by_idle_ = true;
  }
  UpdateUI();
}

void AppController::OnBreakOver(bool play_sound)
{
  // The idle detector only reports changes. A user who went idle during the break was ignored
  // then, and the timers must not run until they are back.
  if (PausesForIdleNow())
  {
    PauseForIdle();
  }

  SoundConfig sound;
  {
    std::lock_guard lock(mutex_);
    sound = config_.sound;
  }
  const BreakSound* const chosen = BreakSoundAt(BreakSoundIndex(sound.break_end));
  if (play_sound && sound.enabled && sound_player_ && chosen != nullptr)
  {
    static_cast<void>(sound_player_->Play(chosen->id));
  }
}

void AppController::OnUserIdle()
{
  bool should_pause = false;
  {
    std::lock_guard lock(mutex_);
    should_pause = config_.idle.pause_on_idle;
  }

  spdlog::info("AppController: User became idle (config: pause_on_idle={})", should_pause);

  if (should_pause)
  {
    PauseForIdle();
  }
}

void AppController::OnUserActive()
{
  bool was_paused_by_idle = false;
  bool was_reset_short_on_idle = false;
  bool was_reset_long_on_idle = false;
  {
    std::lock_guard lock(mutex_);
    was_paused_by_idle = is_paused_by_idle_;
    was_reset_short_on_idle = reset_short_on_idle_triggered_;
    was_reset_long_on_idle = reset_long_on_idle_triggered_;
    reset_short_on_idle_triggered_ = false;
    reset_long_on_idle_triggered_ = false;
  }

  spdlog::info(
      "AppController: User became active (was_paused_by_idle={}, was_reset_short_on_idle={}, "
      "was_reset_long_on_idle={})",
      was_paused_by_idle, was_reset_short_on_idle, was_reset_long_on_idle);

  // Only auto-resume if we paused due to idle
  if (!was_paused_by_idle)
  {
    return;
  }

  bool resumed = false;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (GetCurrentStateSnapshot() == State::kPaused)
    {
      spdlog::info("Resuming after idle");
      resumed = state_machine_->ProcessEvent(UserActiveEvent{}).success;
      if (resumed)
      {
        scheduler_->Resume();
        std::lock_guard lock(mutex_);
        is_paused_by_idle_ = false;
      }
    }
  }
  if (resumed)
  {
    UpdateUI();
  }
}

void AppController::OnNotificationAction(platform::NotificationAction action)
{
  spdlog::info("Notification action: {}", static_cast<int>(action));

  // A toast shown before skipping or snoozing was turned off still has the button.
  bool allowed = true;
  {
    std::lock_guard lock(mutex_);
    allowed = (action != platform::NotificationAction::SkipBreak || config_.overlay.allow_skip) &&
              (action != platform::NotificationAction::SnoozeBreak || config_.overlay.allow_snooze);
  }
  if (!allowed)
  {
    spdlog::info("Ignoring the toast button: the settings no longer allow it");
    action = platform::NotificationAction::Dismissed;
  }

  if (action == platform::NotificationAction::Clicked)
  {
    ShowMainWindow();
  }

  bool handled_immediately = false;
  if (action == platform::NotificationAction::SkipBreak ||
      action == platform::NotificationAction::SnoozeBreak)
  {
    if (GetCurrentStateSnapshot() == State::kBreakActive)
    {
      if (action == platform::NotificationAction::SkipBreak)
      {
        OnSkip();
      }
      else
      {
        OnSnooze();
      }
      handled_immediately = true;
    }
  }

  {
    std::lock_guard lock(mutex_);
    if (action == platform::NotificationAction::SkipBreak ||
        action == platform::NotificationAction::SnoozeBreak)
    {
      if (handled_immediately)
      {
        pending_notification_action_.reset();
        pending_notification_break_.reset();
      }
      else
      {
        pending_notification_action_ = action;
      }
    }
    if (action == platform::NotificationAction::Dismissed ||
        action == platform::NotificationAction::Clicked)
    {
      pending_notification_action_.reset();
    }
    active_toast_id_ = -1;
  }
}

void AppController::ShowPreBreakNotification(BreakType type, Duration time_until)
{
  NotificationConfig notification_config;
  platform::ToastActions actions;
  {
    std::lock_guard lock(mutex_);
    notification_config = config_.notification;
    actions = {.skip = config_.overlay.allow_skip, .snooze = config_.overlay.allow_snooze};
    pending_notification_break_ = type;
    pending_notification_action_.reset();
  }

  if (!notification_config.enabled)
  {
    return;
  }
  if (!EnsureNotificationManagerInitialized())
  {
    return;
  }

  const auto [dnd_state, should_suppress] = EvaluateDndSuppression(
      notification_config.respect_dnd, notification_config.respect_fullscreen);
  if (should_suppress)
  {
    spdlog::info(
        "Notification suppressed before toast: state={}, respect_dnd={}, respect_fullscreen={}",
        platform::DndStateToString(dnd_state), notification_config.respect_dnd,
        notification_config.respect_fullscreen);
    return;
  }

  std::string message;
  {
    std::lock_guard scheduler_lock(scheduler_mutex_);
    if (scheduler_)
    {
      message = scheduler_->GetUpcomingMessage(type);
    }
  }
  if (message.empty())
  {
    message = "Time to take a break";
  }

  const std::string title =
      std::format("{} break in {} seconds", BreakTypeToString(type), time_until.count());
  const auto toast_id = notification_manager_->Show(title, message, actions);
  {
    std::lock_guard lock(mutex_);
    active_toast_id_ = toast_id;
  }
}

bool AppController::EnsureNotificationManagerInitialized()
{
  if (!notification_manager_)
  {
    notification_manager_ =
        CreateWith(options_.platform.notification_manager, &platform::CreateNotificationManager);
    if (!notification_manager_)
    {
      spdlog::warn("Failed to create notification manager");
      return false;
    }

    notification_manager_->SetOnAction(
        [this](platform::NotificationAction action)
        { PostToUiThread([this, action]() { OnNotificationAction(action); }); });
  }

  if (!notification_manager_->IsSupported())
  {
    spdlog::warn("Toast notifications are not supported on this system");
    return false;
  }

  if (!notification_manager_->Initialize())
  {
    spdlog::warn("Notification manager initialization failed");
    return false;
  }

  return true;
}

void AppController::EnsureDndDetectorState(bool should_enable)
{
  if (EnvFlagEnabled("BLINKBREAK_DISABLE_DND"))
  {
    if (dnd_detector_ && dnd_detector_->IsRunning())
    {
      dnd_detector_->Stop();
    }
    return;
  }

  if (!dnd_detector_)
  {
    dnd_detector_ = CreateWith(options_.platform.dnd_detector, &platform::CreateDndDetector);
    if (!dnd_detector_)
    {
      return;
    }

    dnd_detector_->SetOnDndChange(
        [this](bool is_dnd_active)
        { spdlog::info("DND state changed: {}", is_dnd_active ? "active" : "inactive"); });
  }

  if (should_enable)
  {
    if (!dnd_detector_->IsRunning())
    {
      // The detector's poll thread logs the initial state once its first query finishes.
      dnd_detector_->Start();
      spdlog::info("DND detection enabled");
    }
    return;
  }

  if (dnd_detector_->IsRunning())
  {
    dnd_detector_->Stop();
    spdlog::info("DND detection disabled");
  }
}

void AppController::EnsureCallDetectorState(bool should_enable)
{
  if (!call_detector_ || call_detector_->IsRunning() == should_enable)
  {
    return;
  }
  if (should_enable)
  {
    call_detector_->Start();
  }
  else
  {
    call_detector_->Stop();
  }
  spdlog::info("Call detection {}", should_enable ? "enabled" : "disabled");
}

bool AppController::IsInCall() const
{
  return call_detector_ && call_detector_->IsInCall();
}

std::pair<platform::DndState, bool> AppController::EvaluateDndSuppression(bool respect_dnd,
                                                                          bool respect_fullscreen)
{
  if (!dnd_detector_)
  {
    return {platform::DndState::AcceptsNotifications, false};
  }

  // The state the detector's poll thread last observed, at most one polling interval old.
  // Never query the OS here: this runs on the UI thread before a toast, and on the timer
  // thread under scheduler_mutex_ at break start, and the Quiet Hours probe starts a process.
  const auto state = dnd_detector_->GetState();
  const bool is_active = state != platform::DndState::AcceptsNotifications;
  const bool is_fullscreen = state == platform::DndState::Busy ||
                             state == platform::DndState::FullScreenD3D ||
                             state == platform::DndState::WindowsStoreApp;

  if (!is_active)
  {
    return {state, false};
  }

  return {state, is_fullscreen ? respect_fullscreen : respect_dnd};
}

void AppController::ApplyThemeToMainWindow()
{
  if (!main_window_)
  {
    return;
  }

  ThemeConfig theme;
  {
    std::lock_guard lock(mutex_);
    theme = config_.theme;
  }

  ApplyThemeProperties(*main_window_, theme);
}

}  // namespace blinkbreak
