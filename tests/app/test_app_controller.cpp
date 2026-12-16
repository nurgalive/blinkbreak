/// @file test_app_controller.cpp
/// @brief Tests for AppController with mock platform services on Slint's testing backend.

#include <slint.h>

#include <chrono>
#include <filesystem>
#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "blinkbreak/version.hpp"
#include "core/build_info.hpp"
#include "core/config_manager.hpp"
#include "core/usage_history.hpp"
#include "main_window.h"
#include "overlay.h"
#include "test_harness.hpp"
#include "ui/overlay_manager.hpp"

namespace blinkbreak::testing
{
namespace
{

using namespace std::chrono_literals;
using ::testing::Contains;
using ::testing::ElementsAre;

std::string ToStdString(const slint::SharedString& value)
{
  return std::string(value.data(), value.size());
}

/// 60 s short breaks of 10 s, no long breaks, a 10 s warning and a 30 s snooze.
AppConfig QuickConfig()
{
  AppConfig config = TestHarness::DefaultTestConfig();
  config.short_break.interval = Duration(60);
  config.short_break.duration = Duration(10);
  config.long_break.enabled = false;
  config.notification.warning_time = Duration(10);
  config.overlay.snooze_duration = Duration(30);
  return config;
}

class AppControllerTest : public ::testing::Test
{
protected:
  [[nodiscard]] AppController& Controller() { return harness_.GetController(); }

  [[nodiscard]] const slint::ComponentHandle<MainWindow>& Window()
  {
    return *Controller().GetMainWindow();
  }

  [[nodiscard]] bool WindowVisible() { return Window()->window().is_visible(); }

  [[nodiscard]] std::vector<slint::ComponentHandle<BreakOverlay>> Overlays()
  {
    return Controller().GetOverlayManager()->GetWindows();
  }

  TestHarness harness_;
};

// --- Startup ---

TEST_F(AppControllerTest, AutoStartRunsTheTimersAndShowsTrayAndWindow)
{
  harness_.Initialize(QuickConfig());

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_TRUE(harness_.GetTrayIcon().IsVisible());
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Contains("Pause"));
  EXPECT_TRUE(WindowVisible());
  EXPECT_EQ(Controller().GetStatusText(), "Running");
}

TEST_F(AppControllerTest, WithoutAutoStartTheTrayStartsTheTimers)
{
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);
  ASSERT_EQ(harness_.GetCurrentState(), State::kIdle);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Start"));
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Contains("Pause"));
}

TEST_F(AppControllerTest, StartMinimizedShowsOnlyTheTrayIcon)
{
  auto config = QuickConfig();
  config.start_minimized = true;
  harness_.Initialize(config);

  EXPECT_TRUE(harness_.GetTrayIcon().IsVisible());
  EXPECT_FALSE(WindowVisible());
}

TEST_F(AppControllerTest, StartMinimizedWithoutATrayIconShowsTheWindow)
{
  auto config = QuickConfig();
  config.start_minimized = true;
  harness_.Initialize(config, [this] { harness_.GetTrayIcon().SetShowSucceeds(false); });

  EXPECT_TRUE(WindowVisible()) << "without a tray icon the window is the only way in";
}

// --- Breaks and the overlay ---

TEST_F(AppControllerTest, BreakCoversEveryMonitorAndEndsOnItsOwn)
{
  harness_.Initialize(QuickConfig(), [this] { harness_.GetMonitorManager().SetDualMonitors(); });

  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  const auto windows = Overlays();
  ASSERT_EQ(windows.size(), 2u);
  EXPECT_THAT(QuickConfig().short_break.messages, Contains(ToStdString(windows[0]->get_message())));
  EXPECT_EQ(ToStdString(windows[0]->get_break_type()), "Short");
  EXPECT_EQ(Controller().GetStatusText(), "Break active");

  const auto at_start = ToStdString(windows[0]->get_time_remaining());
  harness_.AdvanceTime(3s);
  EXPECT_NE(ToStdString(windows[0]->get_time_remaining()), at_start) << "the countdown runs";

  harness_.AdvanceTime(8s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_FALSE(harness_.IsOverlayVisible());
  EXPECT_EQ(Controller().GetShortBreakCount(), 1);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

TEST_F(AppControllerTest, SkipOnTheOverlayCountsASkippedBreak)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_TRUE(harness_.IsOverlayVisible());

  harness_.SimulateSkip();

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_FALSE(harness_.IsOverlayVisible());
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
  EXPECT_EQ(Controller().GetShortBreakCount(), 0);
  ASSERT_TRUE(harness_.GetTimeUntilBreak().has_value());
  EXPECT_GT(*harness_.GetTimeUntilBreak(), Duration(55)) << "the interval starts again";
}

TEST_F(AppControllerTest, SnoozeOnTheOverlayBringsTheBreakBack)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);

  harness_.SimulateSnooze();
  EXPECT_EQ(harness_.GetCurrentState(), State::kSnoozed);
  EXPECT_FALSE(harness_.IsOverlayVisible());

  harness_.AdvanceTime(30s + 200ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_TRUE(harness_.IsOverlayVisible());
}

TEST_F(AppControllerTest, OverlayOffersOnlyTheAllowedActions)
{
  auto config = QuickConfig();
  config.overlay.allow_skip = false;
  config.overlay.allow_snooze = false;
  harness_.Initialize(config);
  harness_.AdvanceTime(60s + 200ms);

  const auto windows = Overlays();
  ASSERT_FALSE(windows.empty());
  EXPECT_FALSE(windows[0]->get_can_skip());
  EXPECT_FALSE(windows[0]->get_can_snooze());
}

// --- Do Not Disturb ---

TEST_F(AppControllerTest, DndSuppressesTheBreakAndRestartsTheTimers)
{
  harness_.Initialize(QuickConfig());
  harness_.SetDndActive(true);

  harness_.AdvanceTime(60s + 200ms);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_FALSE(harness_.IsOverlayVisible());
  EXPECT_EQ(Controller().GetSuppressedBreakCount(), 1);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0) << "a suppressed break is not a skip";
  ASSERT_TRUE(harness_.GetTimeUntilBreak().has_value());
  EXPECT_GT(*harness_.GetTimeUntilBreak(), Duration(55));
}

TEST_F(AppControllerTest, FullScreenAppIsIgnoredUnlessRespectFullscreenIsOn)
{
  auto config = QuickConfig();
  config.notification.respect_fullscreen = false;
  harness_.Initialize(config);
  harness_.SetFullScreenActive(true);
  harness_.AdvanceTime(60s + 200ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive) << "respect_dnd alone";

  config.notification.respect_fullscreen = true;
  harness_.Initialize(config);
  harness_.SetFullScreenActive(true);
  harness_.AdvanceTime(60s + 200ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetSuppressedBreakCount(), 1);
}

TEST_F(AppControllerTest, DndDetectorRunsOnlyWhileSomethingRespectsIt)
{
  auto config = QuickConfig();
  config.notification.respect_dnd = false;
  config.notification.respect_fullscreen = false;
  harness_.Initialize(config);
  EXPECT_FALSE(harness_.GetDndDetector().IsRunning());

  config.notification.respect_dnd = true;
  harness_.UpdateConfig(config);
  EXPECT_TRUE(harness_.GetDndDetector().IsRunning());

  config.notification.respect_dnd = false;
  harness_.UpdateConfig(config);
  EXPECT_FALSE(harness_.GetDndDetector().IsRunning());
}

// --- Toasts ---

TEST_F(AppControllerTest, WarningShowsAToastThatTheBreakRemoves)
{
  harness_.Initialize(QuickConfig());

  harness_.AdvanceTime(50s + 200ms);
  auto& toasts = harness_.GetNotificationManager();
  ASSERT_EQ(toasts.GetShowCount(), 1);
  EXPECT_EQ(toasts.GetLastTitle(), "Short break in 10 seconds");
  EXPECT_TRUE(toasts.IsVisible(1));

  harness_.AdvanceTime(10s);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_FALSE(toasts.IsVisible(1));
}

TEST_F(AppControllerTest, DndSuppressesTheToast)
{
  harness_.Initialize(QuickConfig());
  harness_.SetDndActive(true);

  harness_.AdvanceTime(50s + 200ms);

  EXPECT_EQ(harness_.GetNotificationManager().GetShowCount(), 0);
}

TEST_F(AppControllerTest, DisabledNotificationsShowNoToast)
{
  auto config = QuickConfig();
  config.notification.enabled = false;
  harness_.Initialize(config);

  harness_.AdvanceTime(50s + 200ms);

  EXPECT_EQ(harness_.GetNotificationManager().GetShowCount(), 0);
}

TEST_F(AppControllerTest, TurningNotificationsOffHidesTheShownToast)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);
  ASSERT_TRUE(harness_.GetNotificationManager().IsVisible(1));

  auto config = harness_.GetConfig();
  config.notification.enabled = false;
  harness_.UpdateConfig(config);

  EXPECT_FALSE(harness_.GetNotificationManager().IsVisible(1));
}

TEST_F(AppControllerTest, ToastSkipBeforeTheBreakSkipsItWhenItIsDue)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);

  harness_.SimulateNotificationAction(platform::NotificationAction::SkipBreak);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning) << "the break is not due yet";

  harness_.AdvanceTime(10s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(harness_.GetStats().short_breaks_triggered, 0) << "no overlay was shown";
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
}

TEST_F(AppControllerTest, ToastSnoozeBeforeTheBreakSnoozesItWhenItIsDue)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);

  harness_.SimulateNotificationAction(platform::NotificationAction::SnoozeBreak);
  harness_.AdvanceTime(10s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kSnoozed);
  EXPECT_FALSE(harness_.IsOverlayVisible());
}

TEST_F(AppControllerTest, ToastDismissalCancelsAnEarlierAction)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);

  harness_.SimulateNotificationAction(platform::NotificationAction::SkipBreak);
  harness_.SimulateNotificationAction(platform::NotificationAction::Dismissed);
  harness_.AdvanceTime(10s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
}

TEST_F(AppControllerTest, ToastSkipDuringTheBreakEndsIt)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);

  harness_.SimulateNotificationAction(platform::NotificationAction::SkipBreak);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
}

TEST_F(AppControllerTest, ToastOffersOnlyTheAllowedActions)
{
  auto config = QuickConfig();
  config.overlay.allow_skip = false;
  harness_.Initialize(config);
  harness_.AdvanceTime(50s + 200ms);

  auto& toasts = harness_.GetNotificationManager();
  ASSERT_EQ(toasts.GetShowCount(), 1);
  EXPECT_FALSE(toasts.GetLastActions().skip);
  EXPECT_TRUE(toasts.GetLastActions().snooze);
}

TEST_F(AppControllerTest, ToastSkipIsIgnoredOnceSkippingIsNotAllowed)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);
  ASSERT_TRUE(harness_.GetNotificationManager().GetLastActions().skip);

  // The toast with a Skip button is still on screen when the user turns skipping off.
  auto config = harness_.GetConfig();
  config.overlay.allow_skip = false;
  harness_.UpdateConfig(config);
  harness_.SimulateNotificationAction(platform::NotificationAction::SkipBreak);
  harness_.AdvanceTime(10s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

TEST_F(AppControllerTest, ToastSnoozeDuringTheBreakIsIgnoredOnceSnoozingIsNotAllowed)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);

  auto config = harness_.GetConfig();
  config.overlay.allow_snooze = false;
  harness_.UpdateConfig(config);
  harness_.SimulateNotificationAction(platform::NotificationAction::SnoozeBreak);

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_TRUE(harness_.IsOverlayVisible());
}

TEST_F(AppControllerTest, ToastClickShowsTheMainWindow)
{
  auto config = QuickConfig();
  config.start_minimized = true;
  harness_.Initialize(config);
  harness_.AdvanceTime(50s + 200ms);
  ASSERT_FALSE(WindowVisible());

  harness_.SimulateNotificationClick();

  EXPECT_TRUE(WindowVisible());
}

// --- Idle detection ---

TEST_F(AppControllerTest, IdlePausesAndActivityResumes)
{
  harness_.Initialize(QuickConfig());

  harness_.SimulateIdle(5min + 1s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_TRUE(harness_.IsPausedByIdle());
  EXPECT_EQ(Controller().GetStatusText(), "Idle - Paused");
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Contains("Start"));

  harness_.SimulateActivity();
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_FALSE(harness_.IsPausedByIdle());
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Contains("Pause"));
}

TEST_F(AppControllerTest, ActivityDoesNotResumeAManualPause)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause"));
  harness_.Pump();
  ASSERT_EQ(harness_.GetCurrentState(), State::kPaused);

  harness_.SimulateIdle(5min + 1s);
  harness_.SimulateActivity();

  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
}

TEST_F(AppControllerTest, LongIdleCountsBothBreaksAsTaken)
{
  auto config = TestHarness::DefaultTestConfig();
  harness_.Initialize(config);

  harness_.SimulateIdle(config.idle.reset_short_threshold + 1s);
  harness_.AdvanceTime(200ms);

  EXPECT_EQ(Controller().GetShortIdleSkippedCount(), 1);
  EXPECT_EQ(Controller().GetLongIdleSkippedCount(), 1);
  EXPECT_EQ(Controller().GetStatusText(), "Idle - Breaks reset");

  // Once per idle period.
  harness_.AdvanceTime(1s);
  EXPECT_EQ(Controller().GetShortIdleSkippedCount(), 1);
}

TEST_F(AppControllerTest, TurningIdleDetectionOnStartsTheDetector)
{
  auto config = QuickConfig();
  config.idle.enabled = false;
  harness_.Initialize(config);
  EXPECT_FALSE(harness_.GetIdleDetector().IsRunning());

  config.idle.enabled = true;
  harness_.UpdateConfig(config);

  EXPECT_TRUE(harness_.GetIdleDetector().IsRunning());
  harness_.SimulateIdle(5min + 1s);
  EXPECT_TRUE(harness_.IsPausedByIdle()) << "the new detector's callbacks are wired";
}

// --- Configuration and the settings tab ---

TEST_F(AppControllerTest, UpdateConfigSavesTheFileAndRestartsTheTimers)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(20s);

  auto config = harness_.GetConfig();
  config.short_break.interval = Duration(120);
  EXPECT_TRUE(Controller().UpdateConfig(config).empty());

  const auto saved = ConfigManager().Load(harness_.GetConfigPath());
  ASSERT_TRUE(saved.has_value());
  EXPECT_EQ(saved->short_break.interval, Duration(120));
  ASSERT_TRUE(harness_.GetTimeUntilBreak().has_value());
  EXPECT_GT(*harness_.GetTimeUntilBreak(), Duration(115));
}

TEST_F(AppControllerTest, UpdateConfigRejectsAnInvalidConfigAndKeepsTheFile)
{
  harness_.Initialize(QuickConfig());

  auto config = harness_.GetConfig();
  config.short_break.duration = Duration(600);  // longer than the interval
  const auto errors = Controller().UpdateConfig(config);

  ASSERT_FALSE(errors.empty());
  EXPECT_THAT(errors, Contains(::testing::Field(&ConfigError::field, "short_break.duration")));
  EXPECT_EQ(harness_.GetConfig().short_break.duration, Duration(10));
  EXPECT_EQ(ConfigManager().Load(harness_.GetConfigPath())->short_break.duration, Duration(10));
}

TEST_F(AppControllerTest, UnchangedConfigIsNotSavedAgain)
{
  harness_.Initialize(QuickConfig());
  std::filesystem::remove(harness_.GetConfigPath());

  EXPECT_TRUE(Controller().UpdateConfig(harness_.GetConfig()).empty());

  EXPECT_FALSE(std::filesystem::exists(harness_.GetConfigPath()));
}

TEST_F(AppControllerTest, SettingsTabShowsTheErrorNextToTheField)
{
  harness_.Initialize(QuickConfig());

  Window()->set_short_interval_minutes("not a number");
  Window()->invoke_settings_changed();

  EXPECT_FALSE(ToStdString(Window()->get_short_interval_error()).empty());
  EXPECT_EQ(harness_.GetConfig().short_break.interval, Duration(60));
}

TEST_F(AppControllerTest, SettingsTabSavesAnEditedField)
{
  harness_.Initialize(QuickConfig());

  Window()->set_short_interval_minutes("2");
  Window()->invoke_settings_changed();
  harness_.Pump();

  EXPECT_EQ(harness_.GetConfig().short_break.interval, Duration(120));
  EXPECT_TRUE(ToStdString(Window()->get_validation_error()).empty());
  EXPECT_EQ(ConfigManager().Load(harness_.GetConfigPath())->short_break.interval, Duration(120));
}

TEST_F(AppControllerTest, SettingsTabShowsAndSavesTheBreakTypeActionAndStartupSwitches)
{
  harness_.Initialize(QuickConfig());
  EXPECT_TRUE(Window()->get_short_enabled());
  EXPECT_FALSE(Window()->get_long_enabled());
  EXPECT_TRUE(Window()->get_overlay_allow_skip());
  EXPECT_TRUE(Window()->get_auto_start());

  Window()->set_overlay_allow_skip(false);
  Window()->set_start_minimized(true);
  Window()->invoke_settings_changed();
  harness_.Pump();

  const auto saved = ConfigManager().Load(harness_.GetConfigPath());
  ASSERT_TRUE(saved.has_value());
  EXPECT_FALSE(saved->overlay.allow_skip);
  EXPECT_TRUE(saved->start_minimized);
  EXPECT_FALSE(saved->long_break.enabled);
}

TEST_F(AppControllerTest, SettingsTabShowsAndSavesTheDimming)
{
  auto config = QuickConfig();
  config.overlay.opacity = 0.853f;
  harness_.Initialize(config);
  EXPECT_FLOAT_EQ(Window()->get_overlay_dimming(), 85.0F);

  Window()->set_overlay_dimming(40.0F);
  Window()->invoke_settings_changed();
  harness_.Pump();

  EXPECT_FLOAT_EQ(harness_.GetConfig().overlay.opacity, 0.4F);
}

TEST_F(AppControllerTest, StartWithWindowsSwitchShowsWhatWindowsHas)
{
  harness_.Initialize(QuickConfig(),
                      [this] { harness_.GetLaunchAtLogin().SetEnabledOutside(true); });
  EXPECT_TRUE(Window()->get_start_with_windows());

  // Turned off in Task Manager while the app runs: the tab shows it the next time it opens.
  harness_.GetLaunchAtLogin().SetEnabledOutside(false);
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Settings..."));
  harness_.Pump();

  EXPECT_FALSE(Window()->get_start_with_windows());
}

TEST_F(AppControllerTest, StartWithWindowsSwitchChangesWindowsNotTheConfig)
{
  harness_.Initialize(QuickConfig());
  const AppConfig config_before = harness_.GetConfig();

  Window()->set_start_with_windows(true);
  Window()->invoke_start_with_windows_changed();
  harness_.Pump();

  EXPECT_TRUE(harness_.GetLaunchAtLogin().IsEnabled());
  EXPECT_TRUE(Window()->get_start_with_windows());
  EXPECT_EQ(harness_.GetConfig(), config_before);
  EXPECT_TRUE(ToStdString(Window()->get_start_with_windows_error()).empty());
}

TEST_F(AppControllerTest, StartWithWindowsSwitchFlipsBackWhenWindowsRefuses)
{
  harness_.Initialize(QuickConfig());
  harness_.GetLaunchAtLogin().SetSetSucceeds(false);

  Window()->set_start_with_windows(true);
  Window()->invoke_start_with_windows_changed();
  harness_.Pump();

  EXPECT_EQ(harness_.GetLaunchAtLogin().GetSetCalls(), 1);
  EXPECT_FALSE(Window()->get_start_with_windows());
  EXPECT_FALSE(ToStdString(Window()->get_start_with_windows_error()).empty());
}

// --- Break now ---

TEST_F(AppControllerTest, BreakNowStartsTheNextBreakAtOnce)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(5s);
  ASSERT_TRUE(Window()->get_can_break_now());

  Window()->invoke_break_now_clicked();
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  ASSERT_TRUE(harness_.IsOverlayVisible());
  EXPECT_EQ(ToStdString(Overlays()[0]->get_break_type()), "Short");

  harness_.AdvanceTime(10s + 200ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetShortBreakCount(), 1);
  // 55 s were left when the break started; the interval starts over after it.
  const auto next = Controller().GetTimeUntilNextBreak();
  ASSERT_TRUE(next.has_value());
  EXPECT_GE(*next, Duration(59));
}

TEST_F(AppControllerTest, BreakNowDoesNothingUntilTheTimersRun)
{
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);
  EXPECT_FALSE(Window()->get_can_break_now());

  Controller().OnBreakNow();
  harness_.Pump();
  EXPECT_EQ(harness_.GetCurrentState(), State::kIdle);

  Controller().OnStart();
  Controller().OnPause();
  harness_.AdvanceTime(1s);
  EXPECT_FALSE(Window()->get_can_break_now());

  Controller().OnBreakNow();
  harness_.Pump();
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_FALSE(harness_.IsOverlayVisible());
}

TEST_F(AppControllerTest, BreakNowDuringASnoozeStartsTheBreak)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  Controller().OnSnooze();
  harness_.AdvanceTime(1s);
  ASSERT_EQ(harness_.GetCurrentState(), State::kSnoozed);
  ASSERT_TRUE(Window()->get_can_break_now());

  Window()->invoke_break_now_clicked();
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_TRUE(harness_.IsOverlayVisible());
}

// Do Not Disturb holds back breaks that come on their own, not one the user asks for.
TEST_F(AppControllerTest, BreakNowShowsTheBreakDuringDoNotDisturb)
{
  harness_.Initialize(QuickConfig());
  harness_.SetDndState(platform::DndState::DoNotDisturbActive);

  Window()->invoke_break_now_clicked();
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_TRUE(harness_.IsOverlayVisible());
  EXPECT_EQ(Controller().GetSuppressedBreakCount(), 0);
}

TEST_F(AppControllerTest, BreakNowIsNotUndoneByAnEarlierToastSkip)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);
  harness_.SimulateNotificationAction(platform::NotificationAction::SkipBreak);

  Window()->invoke_break_now_clicked();
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_TRUE(harness_.IsOverlayVisible());
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

TEST_F(AppControllerTest, TimerTabRingCountsDownToTheLongBreakWhenShortBreaksAreOff)
{
  auto config = TestHarness::DefaultTestConfig();
  config.short_break.enabled = false;
  harness_.Initialize(config);
  EXPECT_TRUE(Window()->get_next_break_long());

  harness_.AdvanceTime(1s);
  EXPECT_TRUE(Window()->get_next_break_long());
  EXPECT_EQ(ToStdString(Window()->get_other_countdown_text()), "Short breaks are off");
}

TEST_F(AppControllerTest, TimerTabSaysWhichBreakTypesAreOff)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(1s);
  EXPECT_FALSE(Window()->get_short_breaks_off());
  EXPECT_TRUE(Window()->get_long_breaks_off());

  auto config = harness_.GetConfig();
  config.short_break.enabled = false;
  config.long_break.enabled = true;
  harness_.UpdateConfig(config);
  harness_.AdvanceTime(1s);

  EXPECT_TRUE(Window()->get_short_breaks_off());
  EXPECT_FALSE(Window()->get_long_breaks_off());
  EXPECT_EQ(ToStdString(Window()->get_short_countdown_text()), "Short breaks are off");
}

TEST_F(AppControllerTest, TraySettingsOpensTheSettingsTab)
{
  auto config = QuickConfig();
  config.start_minimized = true;
  harness_.Initialize(config);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Settings..."));
  harness_.Pump();

  EXPECT_EQ(Window()->get_current_tab(), 2);
  EXPECT_TRUE(WindowVisible());
}

// --- Usage history ---

constexpr std::chrono::year_month_day kSecondDay{std::chrono::year{2026}, std::chrono::December,
                                                 std::chrono::day{16}};

TEST_F(AppControllerTest, TakenBreakIsSavedToTheHistoryAtOnce)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);

  harness_.AdvanceTime(11s);

  const UsageHistory saved = LoadUsageHistory(harness_.GetStatisticsPath());
  EXPECT_EQ(saved.Day(TestHarness::kFirstDay).short_breaks, 1);
  EXPECT_EQ(saved.Day(TestHarness::kFirstDay).short_skipped, 0);
}

TEST_F(AppControllerTest, SkippedBreakIsSavedAsSkipped)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);

  harness_.SimulateSkip();
  harness_.AdvanceTime(200ms);

  const UsageHistory saved = LoadUsageHistory(harness_.GetStatisticsPath());
  EXPECT_EQ(saved.Day(TestHarness::kFirstDay).short_skipped, 1);
  EXPECT_EQ(saved.Day(TestHarness::kFirstDay).short_breaks, 0);
}

TEST_F(AppControllerTest, IdleBreaksAreSavedAsTaken)
{
  const auto config = TestHarness::DefaultTestConfig();
  harness_.Initialize(config);

  harness_.SimulateIdle(config.idle.reset_short_threshold + 1s);
  harness_.AdvanceTime(200ms);

  const DailyUsage day = LoadUsageHistory(harness_.GetStatisticsPath()).Day(TestHarness::kFirstDay);
  EXPECT_EQ(day.short_breaks, 1);
  EXPECT_EQ(day.long_breaks, 1);
  EXPECT_EQ(day.idle_breaks, 2);
}

TEST_F(AppControllerTest, ScreenTimeAloneWaitsForTheSaveInterval)
{
  harness_.Initialize(QuickConfig());

  harness_.AdvanceTime(30s);
  EXPECT_FALSE(std::filesystem::exists(harness_.GetStatisticsPath()))
      << "a minute of real time has not passed";

  Controller().Stop();
  EXPECT_EQ(
      LoadUsageHistory(harness_.GetStatisticsPath()).Day(TestHarness::kFirstDay).tracked_seconds,
      30);
}

TEST_F(AppControllerTest, ScreenTimeIsSavedOnceTheSaveIntervalHasPassed)
{
  harness_.SetStatisticsSaveInterval(0ms);
  harness_.Initialize(QuickConfig());

  harness_.AdvanceTime(5s);

  EXPECT_EQ(
      LoadUsageHistory(harness_.GetStatisticsPath()).Day(TestHarness::kFirstDay).tracked_seconds,
      5);
}

TEST_F(AppControllerTest, ScreenTimeGoesToTheDayItWasTrackedOn)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(30s);

  harness_.SetToday(kSecondDay);
  harness_.AdvanceTime(20s);

  const UsageHistory history = Controller().GetUsageHistory();
  EXPECT_EQ(history.Day(TestHarness::kFirstDay).tracked_seconds, 30);
  EXPECT_EQ(history.Day(kSecondDay).tracked_seconds, 20);
}

TEST_F(AppControllerTest, TimerTabCardShowsTodayFromTheSavedHistory)
{
  UsageHistory history;
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, true);
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kLong, true);
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, false);
  history.AddTrackedTime(TestHarness::kFirstDay, 2h);
  history.RecordBreak(kSecondDay, BreakType::kShort, true);
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), history.ToJson()));

  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);

  EXPECT_EQ(Window()->get_today_breaks_taken(), 2);
  EXPECT_EQ(Window()->get_today_breaks_skipped(), 1);
  EXPECT_EQ(ToStdString(Window()->get_today_tracked_time()), "02:00:00");
}

TEST_F(AppControllerTest, TimerTabCardStartsAgainOnANewDay)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(71s);
  ASSERT_EQ(Window()->get_today_breaks_taken(), 1);

  harness_.SetToday(kSecondDay);
  harness_.AdvanceTime(200ms);

  EXPECT_EQ(Window()->get_today_breaks_taken(), 0);
  EXPECT_EQ(Controller().GetUsageHistory().Day(TestHarness::kFirstDay).short_breaks, 1);
}

TEST_F(AppControllerTest, StatisticsTabShowsTheLastWeekAndMonth)
{
  const auto days_ago = [](int days)
  {
    return std::chrono::year_month_day{std::chrono::sys_days{TestHarness::kFirstDay} -
                                       std::chrono::days{days}};
  };
  UsageHistory history;
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, true);
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, true);
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, false);
  for (int i = 0; i < 4; ++i)
  {
    history.RecordBreak(days_ago(3), BreakType::kShort, true);
  }
  history.AddTrackedTime(days_ago(3), 90min);
  for (int i = 0; i < 5; ++i)
  {
    history.RecordBreak(days_ago(10), BreakType::kLong, true);
  }
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), history.ToJson()));

  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);

  const auto week = Window()->get_statistics_week_summary();
  EXPECT_EQ(week.taken, 6);
  EXPECT_EQ(week.skipped, 1);
  EXPECT_EQ(ToStdString(week.tracked), "1 h 30 min");
  EXPECT_EQ(week.axis_max, 4);
  EXPECT_EQ(week.gridlines, 4);
  EXPECT_EQ(Window()->get_statistics_month_summary().taken, 11);

  const auto week_days = Window()->get_statistics_week_days();
  ASSERT_EQ(week_days->row_count(), 7U);
  EXPECT_EQ(ToStdString(week_days->row_data(6)->label), "Tue");
  EXPECT_EQ(week_days->row_data(6)->taken, 2);
  EXPECT_EQ(week_days->row_data(3)->taken, 4);
  EXPECT_EQ(Window()->get_statistics_month_days()->row_count(), 30U);

  EXPECT_EQ(ToStdString(Window()->get_statistics_detail()),
            "Today: 2 breaks taken, 1 skipped, 0 min tracked");
  EXPECT_EQ(ToStdString(Window()->get_statistics_all_time()),
            "Since 5 Dec 2026: 11 breaks taken, 1 skipped, 1 h 30 min tracked");
}

TEST_F(AppControllerTest, StatisticsTabCountsANewBreak)
{
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(Window()->get_statistics_week_summary().taken, 0);

  harness_.AdvanceTime(71s);

  EXPECT_EQ(Window()->get_statistics_week_summary().taken, 1);
  EXPECT_EQ(Window()->get_statistics_week_days()->row_data(6)->taken, 1);
  EXPECT_EQ(Window()->get_statistics_month_days()->row_data(29)->taken, 1);
}

TEST_F(AppControllerTest, StatisticsTabMovesOnToANewDay)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(71s);

  harness_.SetToday(kSecondDay);
  harness_.AdvanceTime(200ms);

  const auto week_days = Window()->get_statistics_week_days();
  EXPECT_EQ(week_days->row_data(6)->taken, 0);
  EXPECT_EQ(ToStdString(week_days->row_data(6)->label), "Wed");
  EXPECT_EQ(week_days->row_data(5)->taken, 1);
  EXPECT_EQ(ToStdString(week_days->row_data(5)->detail).rfind("Yesterday: 1 break taken", 0), 0U);
}

TEST_F(AppControllerTest, HistorySurvivesARestart)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(71s);
  ASSERT_EQ(Controller().GetShortBreakCount(), 1);

  harness_.Initialize(QuickConfig());

  EXPECT_EQ(Controller().GetShortBreakCount(), 0) << "the session counts start again";
  EXPECT_EQ(Controller().GetUsageHistory().Day(TestHarness::kFirstDay).short_breaks, 1);
  EXPECT_EQ(Window()->get_today_breaks_taken(), 1);
}

// --- About tab ---

TEST_F(AppControllerTest, AboutTabShowsTheVersionAndTheBuild)
{
  harness_.Initialize(QuickConfig());

  EXPECT_EQ(ToStdString(Window()->get_app_version()), kVersionString);
  EXPECT_EQ(ToStdString(Window()->get_build_date()), BuildDate());
  EXPECT_EQ(ToStdString(Window()->get_build_commit()), BuildCommit());
}

TEST_F(AppControllerTest, AboutTabLinksOpenWithTheUrlOpener)
{
  harness_.Initialize(QuickConfig());

  Window()->invoke_open_url(Window()->get_source_url());
  Window()->invoke_open_url(Window()->get_contact_url());

  EXPECT_THAT(
      harness_.GetUrlOpener().GetOpened(),
      ElementsAre("https://github.com/nurgalive/blinkbreak", "mailto:blinkbreak@nurgalive.com"));
}

// --- Tray and main window ---

TEST_F(AppControllerTest, TrayPauseAndStartToggleTheTimers)
{
  harness_.Initialize(QuickConfig());

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause"));
  harness_.Pump();
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_EQ(Controller().GetStatusText(), "Paused");

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Start"));
  harness_.Pump();
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

TEST_F(AppControllerTest, TrayTooltipCountsDownToTheNextBreak)
{
  harness_.Initialize(QuickConfig());

  harness_.AdvanceTime(1s);

  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Short break in 00:59");
}

TEST_F(AppControllerTest, MainWindowButtonsStartAndPause)
{
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);

  Window()->invoke_start_clicked();
  harness_.AdvanceTime(100ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_TRUE(Window()->get_is_running());

  Window()->invoke_pause_clicked();
  harness_.AdvanceTime(100ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_FALSE(Window()->get_is_running());
}

TEST_F(AppControllerTest, QuitHidesTheTrayIconAndTheOverlay)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_TRUE(harness_.IsOverlayVisible());

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Quit"));
  harness_.Pump();

  EXPECT_FALSE(harness_.GetTrayIcon().IsVisible());
  EXPECT_FALSE(harness_.IsOverlayVisible());
  EXPECT_FALSE(WindowVisible());
}

}  // namespace
}  // namespace blinkbreak::testing
