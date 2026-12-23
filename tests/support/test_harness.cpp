// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_harness.cpp
/// @brief Implementation of the TestHarness that drives the real AppController.

#include "test_harness.hpp"

#include <slint.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <gtest/gtest.h>

#include "core/config_manager.hpp"
#include "overlay.h"
#include "slint_test_backend.hpp"
#include "ui/overlay_manager.hpp"
#include "ui/ui_thread.hpp"

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#endif

namespace blinkbreak::testing
{
namespace
{

using namespace std::chrono_literals;

/// @brief A new, empty folder under the system temp folder.
std::filesystem::path MakeTempDir()
{
  static std::atomic<int> counter{0};
#ifdef _WIN32
  const auto process = GetCurrentProcessId();
#else
  const int process = 0;
#endif
  const auto dir = std::filesystem::temp_directory_path() /
                   std::format("blinkbreak_harness_{}_{}", process, counter.fetch_add(1));
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir);
  return dir;
}

}  // namespace

TestHarness::TestHarness() : temp_dir_(MakeTempDir()), config_path_(temp_dir_ / "config.json")
{
  InitSlintTestBackend();
  SetTimeOfDay(kStartTime);
}

TestHarness::~TestHarness()
{
  DestroyController();
  std::error_code ec;
  std::filesystem::remove_all(temp_dir_, ec);
}

template <typename Mock, typename Interface>
std::unique_ptr<Interface> TestHarness::TakeMock(std::unique_ptr<Mock>& pending, Mock*& current)
{
  if (!pending)
  {
    pending = std::make_unique<Mock>();
    current = pending.get();
  }
  return std::unique_ptr<Interface>(pending.release());
}

void TestHarness::DestroyController()
{
  if (!controller_)
  {
    return;
  }
  Pump();
  controller_->Stop();
  controller_.reset();
  // A task still queued would run on a destroyed controller.
  EXPECT_EQ(PendingUiTaskCount(), 0) << "the controller left tasks on the event loop";
}

void TestHarness::PrepareController(const std::function<void()>& before_start)
{
  DestroyController();

  clock_base_ += simulated_time_;
  simulated_time_ = DurationMs(0);
  counted_ = TestStats{};
  last_state_ = State::kIdle;
  last_paused_by_idle_ = false;
  last_overlay_visible_ = false;
  last_show_count_ = 0;
  invariant_reported_ = false;

  pending_idle_detector_ = std::make_unique<MockIdleDetector>();
  pending_dnd_detector_ = std::make_unique<MockDndDetector>();
  pending_call_detector_ = std::make_unique<MockCallDetector>();
  pending_notification_manager_ = std::make_unique<MockNotificationManager>();
  pending_monitor_manager_ = std::make_unique<MockMonitorManager>();
  pending_tray_icon_ = std::make_unique<MockTrayIcon>();
  pending_launch_at_login_ = std::make_unique<MockLaunchAtLogin>();
  pending_url_opener_ = std::make_unique<MockUrlOpener>();
  pending_sound_player_ = std::make_unique<MockSoundPlayer>();
  idle_detector_ = pending_idle_detector_.get();
  dnd_detector_ = pending_dnd_detector_.get();
  call_detector_ = pending_call_detector_.get();
  notification_manager_ = pending_notification_manager_.get();
  monitor_manager_ = pending_monitor_manager_.get();
  tray_icon_ = pending_tray_icon_.get();
  launch_at_login_ = pending_launch_at_login_.get();
  url_opener_ = pending_url_opener_.get();
  sound_player_ = pending_sound_player_.get();
  if (before_start)
  {
    before_start();
  }
}

void TestHarness::Initialize(const AppConfig& config, const std::function<void()>& before_start)
{
  PrepareController(before_start);

  // The controller reads its configuration from disk, like the app.
  if (const auto saved = ConfigManager().Save(config, config_path_); !saved)
  {
    ADD_FAILURE() << "Cannot save the test configuration: " << saved.error().message;
  }
  if (!StartController())
  {
    ADD_FAILURE() << "AppController did not initialize";
  }
}

void TestHarness::InitializeFromConfigText(std::string_view text)
{
  PrepareController({});
  std::ofstream(config_path_, std::ios::binary) << text;
  if (!StartController())
  {
    ADD_FAILURE() << "AppController did not initialize";
  }
}

bool TestHarness::StartController()
{
  AppControllerOptions options;
  options.config_path = config_path_;
  options.run_timer_thread = false;
  options.today = [this] { return today_; };
  options.now = [this] { return GetNow(); };
  if (statistics_save_interval_)
  {
    options.statistics_save_interval = *statistics_save_interval_;
  }
  options.platform.idle_detector = [this]
  { return TakeMock<MockIdleDetector, IIdleDetector>(pending_idle_detector_, idle_detector_); };
  options.platform.dnd_detector = [this]
  { return TakeMock<MockDndDetector, IDndDetector>(pending_dnd_detector_, dnd_detector_); };
  options.platform.call_detector = [this]
  { return TakeMock<MockCallDetector, ICallDetector>(pending_call_detector_, call_detector_); };
  options.platform.notification_manager = [this]
  {
    return TakeMock<MockNotificationManager, INotificationManager>(pending_notification_manager_,
                                                                   notification_manager_);
  };
  options.platform.monitor_manager = [this]
  {
    return TakeMock<MockMonitorManager, IMonitorManager>(pending_monitor_manager_,
                                                         monitor_manager_);
  };
  options.platform.tray_icon = [this]
  { return TakeMock<MockTrayIcon, ITrayIcon>(pending_tray_icon_, tray_icon_); };
  // Never the real registry entry.
  options.platform.launch_at_login = [this]
  {
    return TakeMock<MockLaunchAtLogin, ILaunchAtLogin>(pending_launch_at_login_, launch_at_login_);
  };
  // Never a real browser.
  options.platform.url_opener = [this]
  { return TakeMock<MockUrlOpener, IUrlOpener>(pending_url_opener_, url_opener_); };
  // Never a real sound.
  options.platform.sound_player = [this]
  { return TakeMock<MockSoundPlayer, ISoundPlayer>(pending_sound_player_, sound_player_); };

  controller_ = std::make_unique<AppController>(std::move(options));
  if (!controller_->Initialize())
  {
    return false;
  }
  controller_->Start();
  Pump();
  ResetStats();
  return true;
}

AppConfig TestHarness::DefaultTestConfig()
{
  AppConfig config;

  config.short_break.enabled = true;
  config.short_break.interval = Duration(20 * 60);
  config.short_break.duration = Duration(20);
  config.short_break.messages = {"Look away from the screen", "Blink your eyes"};
  config.short_break.rotate_messages = true;

  config.long_break.enabled = true;
  config.long_break.interval = Duration(60 * 60);
  config.long_break.duration = Duration(5 * 60);
  config.long_break.messages = {"Take a walk", "Stretch your body"};
  config.long_break.rotate_messages = true;

  config.idle.enabled = true;
  config.idle.threshold = Duration(5 * 60);
  config.idle.pause_on_idle = true;
  config.idle.reset_short_on_idle = true;
  config.idle.reset_short_threshold = Duration(20 * 60);
  config.idle.reset_long_on_idle = true;
  config.idle.reset_long_threshold = Duration(20 * 60);

  config.notification.enabled = true;
  config.notification.warning_time = Duration(30);
  config.notification.respect_dnd = true;

  config.overlay.opacity = 0.8f;
  config.overlay.show_on_all_monitors = true;
  config.overlay.allow_skip = true;
  config.overlay.allow_snooze = true;
  config.overlay.snooze_duration = Duration(5 * 60);

  config.auto_start = true;
  return config;
}

void TestHarness::InitializeWithDefaults()
{
  Initialize(DefaultTestConfig());
}

void TestHarness::Pump()
{
  PumpSlintEvents();
  Observe();
}

void TestHarness::Observe()
{
  if (!controller_)
  {
    return;
  }

  const State state = controller_->GetState();
  // A preview of the break screen is no break.
  const bool overlay_visible = IsOverlayVisible() && !controller_->IsPreviewingBreak();

  if (overlay_visible && !last_overlay_visible_)
  {
    const auto windows = controller_->GetOverlayManager()->GetWindows();
    bool is_long = false;
    if (!windows.empty())
    {
      const auto break_type = windows.front()->get_break_type();
      is_long = std::string_view(break_type.data(), break_type.size()) == "Long";
    }
    ++(is_long ? counted_.long_breaks_triggered : counted_.short_breaks_triggered);
  }
  if (state == State::kSnoozed && last_state_ != State::kSnoozed)
  {
    ++counted_.breaks_snoozed;
  }
  const bool paused_by_idle = controller_->IsPausedByIdle();
  if (paused_by_idle && !last_paused_by_idle_)
  {
    ++counted_.idle_pauses;
  }
  const int show_count = notification_manager_->GetShowCount();
  if (show_count > last_show_count_)
  {
    counted_.notifications_shown += show_count - last_show_count_;
  }

  last_state_ = state;
  last_paused_by_idle_ = paused_by_idle;
  last_overlay_visible_ = overlay_visible;
  last_show_count_ = show_count;
}

void TestHarness::AdvanceTime(DurationMs duration, DurationMs step_size)
{
  DurationMs remaining = duration;
  while (remaining > DurationMs(0))
  {
    const DurationMs step = std::min(remaining, step_size);
    const bool in_break = controller_->GetState() == State::kBreakActive;

    // A user who is idle stays idle while time passes.
    if (idle_detector_->IsIdle())
    {
      idle_detector_->AdvanceIdleTime(step);
    }
    controller_->Tick(step);
    Pump();

    // Once the event loop has run, the overlay is shown exactly while a break is active or
    // previewed.
    const State state = controller_->GetState();
    const bool overlay_expected = state == State::kBreakActive || controller_->IsPreviewingBreak();
    if (!invariant_reported_ && overlay_expected != IsOverlayVisible())
    {
      invariant_reported_ = true;
      ADD_FAILURE() << "At " << simulated_time_.count() << " ms the state is "
                    << StateToString(state) << " but the overlay is "
                    << (IsOverlayVisible() ? "shown" : "hidden");
    }

    if (in_break)
    {
      counted_.total_break_time += step;
    }
    remaining -= step;
    simulated_time_ += step;
    counted_.total_simulated_time += step;
  }
}

void TestHarness::SimulateSleep(DurationMs duration)
{
  simulated_time_ += duration;
  counted_.total_simulated_time += duration;
  controller_->TickAfterSleep(duration);
  Pump();
}

void TestHarness::SetTimeOfDay(std::chrono::minutes time_of_day)
{
  std::tm local{};
  local.tm_year = static_cast<int>(kFirstDay.year()) - 1900;
  local.tm_mon = static_cast<int>(static_cast<unsigned>(kFirstDay.month())) - 1;
  local.tm_mday = static_cast<int>(static_cast<unsigned>(kFirstDay.day()));
  local.tm_min = static_cast<int>(time_of_day.count());  // mktime() carries over into the hours.
  local.tm_isdst = -1;
  clock_base_ = std::chrono::system_clock::from_time_t(std::mktime(&local)) - simulated_time_;
}

DurationMs TestHarness::AdvanceToNextEvent()
{
  const auto time_until_break = controller_->GetTimeUntilNextBreak();
  if (!time_until_break.has_value())
  {
    return DurationMs(0);
  }
  const auto ms = std::chrono::duration_cast<DurationMs>(*time_until_break) + DurationMs(100);
  AdvanceTime(ms);
  return ms;
}

void TestHarness::SimulateIdle(DurationMs idle_duration)
{
  idle_detector_->SimulateIdle(idle_duration);
  Pump();
}

void TestHarness::SimulateLock(DurationMs locked_duration)
{
  idle_detector_->SimulateLock(locked_duration);
  Pump();
}

void TestHarness::SimulateActivity()
{
  idle_detector_->SimulateActivity();
  Pump();
}

void TestHarness::SimulateSkip()
{
  const auto windows = controller_->GetOverlayManager()->GetWindows();
  if (windows.empty() || !windows.front()->get_can_skip())
  {
    return;
  }
  windows.front()->invoke_skip_clicked();
  Pump();
}

void TestHarness::SimulateSnooze()
{
  const auto windows = controller_->GetOverlayManager()->GetWindows();
  if (windows.empty() || !windows.front()->get_can_snooze())
  {
    return;
  }
  windows.front()->invoke_snooze_clicked();
  Pump();
}

void TestHarness::SimulateNotificationClick()
{
  SimulateNotificationAction(platform::NotificationAction::Clicked);
}

void TestHarness::SimulateNotificationAction(platform::NotificationAction action)
{
  notification_manager_->TriggerAction(action);
  Pump();
}

void TestHarness::SetDndActive(bool active)
{
  if (active)
  {
    dnd_detector_->EnableDnd();
  }
  else
  {
    dnd_detector_->DisableDnd();
  }
}

void TestHarness::SetInCall(bool in_call)
{
  call_detector_->SetInCall(in_call);
}

void TestHarness::SetDeviceApps(std::vector<platform::DeviceApp> apps)
{
  call_detector_->SetApps(std::move(apps));
}

void TestHarness::SetDndState(platform::DndState state)
{
  dnd_detector_->SetState(state);
}

void TestHarness::SetFullScreenActive(bool active)
{
  dnd_detector_->SetFullScreen(active);
}

void TestHarness::SimulateMonitorChange(std::vector<platform::MonitorInfo> monitors)
{
  monitor_manager_->SetMonitors(std::move(monitors));
}

State TestHarness::GetCurrentState() const
{
  return controller_->GetState();
}

bool TestHarness::IsBreakActive() const
{
  return controller_->GetState() == State::kBreakActive;
}

bool TestHarness::IsPaused() const
{
  return controller_->GetState() == State::kPaused;
}

bool TestHarness::IsPausedByIdle() const
{
  return controller_->IsPausedByIdle();
}

bool TestHarness::IsOverlayVisible() const
{
  const auto* overlay = controller_->GetOverlayManager();
  return overlay != nullptr && overlay->IsVisible();
}

std::optional<Duration> TestHarness::GetTimeUntilBreak() const
{
  return controller_->GetTimeUntilNextBreak();
}

BreakType TestHarness::GetNextBreakType() const
{
  return controller_->GetNextBreakType();
}

TestStats TestHarness::GetStats() const
{
  TestStats stats = counted_;
  stats.breaks_skipped =
      controller_->GetShortSkippedCount() + controller_->GetLongSkippedCount() - skipped_baseline_;
  stats.dnd_suppressions = controller_->GetSuppressedBreakCount() - suppressed_baseline_;
  return stats;
}

void TestHarness::ResetStats()
{
  counted_ = TestStats{};
  skipped_baseline_ = controller_->GetShortSkippedCount() + controller_->GetLongSkippedCount();
  suppressed_baseline_ = controller_->GetSuppressedBreakCount();
}

void TestHarness::UpdateConfig(const AppConfig& config)
{
  const auto errors = controller_->UpdateConfig(config);
  for (const auto& error : errors)
  {
    ADD_FAILURE() << "AppController rejected the configuration: " << error.field << ": "
                  << error.message;
  }
  Pump();
}

AppConfig TestHarness::GetConfig() const
{
  return controller_->GetConfig();
}

}  // namespace blinkbreak::testing
