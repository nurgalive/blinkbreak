// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_app_controller.cpp
/// @brief Tests for AppController with mock platform services on Slint's testing backend.

#include <slint.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "blinkbreak/version.hpp"
#include "core/build_info.hpp"
#include "core/config_manager.hpp"
#include "core/saved_state.hpp"
#include "core/usage_history.hpp"
#include "main_window.h"
#include "overlay.h"
#include "test_harness.hpp"
#include "ui/overlay_manager.hpp"
#include "ui/ui_thread.hpp"

namespace blinkbreak::testing
{
namespace
{

using namespace std::chrono_literals;
using ::testing::Contains;
using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::Not;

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

TEST_F(AppControllerTest, ClosingTheBreakScreenDoesNotEndTheBreak)
{
  auto config = QuickConfig();
  config.overlay.allow_skip = false;
  harness_.Initialize(config);
  Controller().OnBreakNow();
  harness_.Pump();
  ASSERT_FALSE(Overlays().empty());

  Overlays()[0]->window().dispatch_close_requested_event();
  harness_.AdvanceTime(1s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  ASSERT_FALSE(Overlays().empty());
  EXPECT_TRUE(Overlays()[0]->window().is_visible());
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

// --- Skip next break ---

TEST_F(AppControllerTest, TraySkipsTheNextBreak)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(20s);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Skip next break"));
  harness_.Pump();

  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(100));
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
  EXPECT_EQ(Controller().GetUsageHistory().Day(harness_.GetToday()).short_skipped, 1);
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Contains("Short break in 1 min"));

  harness_.AdvanceTime(99s);
  EXPECT_EQ(harness_.GetStats().short_breaks_triggered, 0);
  harness_.AdvanceTime(1s + 200ms);
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
}

TEST_F(AppControllerTest, BreakSkippedOnTheToastAndInTheTrayIsOnlyOneBreak)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);
  ASSERT_EQ(harness_.GetNotificationManager().GetShowCount(), 1);
  harness_.SimulateNotificationAction(platform::NotificationAction::SkipBreak);

  Controller().OnSkipNextBreak();
  harness_.AdvanceTime(1s);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);

  // The next one comes, after a toast of its own.
  harness_.AdvanceTime(69s + 200ms);
  EXPECT_EQ(harness_.GetNotificationManager().GetShowCount(), 2);
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
}

TEST_F(AppControllerTest, SkippingTheNextBreakRemovesItsToast)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);
  ASSERT_TRUE(harness_.GetNotificationManager().IsVisible(1));

  Controller().OnSkipNextBreak();

  EXPECT_FALSE(harness_.GetNotificationManager().IsVisible(1));
}

TEST_F(AppControllerTest, SkippingASnoozedBreakEndsTheSnooze)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  Controller().OnSnooze();
  harness_.AdvanceTime(1s);
  ASSERT_EQ(Controller().GetStatusText(), "Snoozed");

  Controller().OnSkipNextBreak();
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetStatusText(), "Running");
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
  const auto next = harness_.GetTimeUntilBreak();
  ASSERT_TRUE(next.has_value());
  EXPECT_GT(*next, Duration(60));

  harness_.AdvanceToNextEvent();
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
}

TEST_F(AppControllerTest, NextBreakCannotBeSkippedWhenSkippingIsNotAllowed)
{
  auto config = QuickConfig();
  config.overlay.allow_skip = false;
  harness_.Initialize(config);
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Not(Contains("Skip next break")));

  Controller().OnSkipNextBreak();

  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(60));
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

TEST_F(AppControllerTest, NextBreakCannotBeSkippedWhilePausedOrDuringABreak)
{
  harness_.Initialize(QuickConfig());
  Controller().OnPause();
  harness_.Pump();
  EXPECT_FALSE(harness_.GetTrayIcon().IsMenuItemEnabled("Skip next break"));
  Controller().OnSkipNextBreak();
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);

  Controller().OnStart();
  Controller().OnBreakNow();
  harness_.AdvanceTime(1s);
  Controller().OnSkipNextBreak();
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

// --- Preview of the break screen ---

TEST_F(AppControllerTest, PreviewShowsTheBreakScreenAndClosesByItself)
{
  auto config = QuickConfig();
  config.overlay.opacity = 0.5f;
  config.overlay.allow_snooze = false;
  harness_.Initialize(config, [this] { harness_.GetMonitorManager().SetDualMonitors(); });
  harness_.AdvanceTime(5s);

  Window()->invoke_preview_break();
  harness_.Pump();

  ASSERT_EQ(Overlays().size(), 2U);
  const auto window = Overlays()[0];
  EXPECT_TRUE(window->get_preview());
  EXPECT_EQ(ToStdString(window->get_break_type()), "Short");
  EXPECT_EQ(ToStdString(window->get_message()), config.short_break.messages[0]);
  EXPECT_EQ(ToStdString(window->get_time_remaining()), "00:10");
  EXPECT_FLOAT_EQ(window->get_overlay_opacity(), 0.5f);
  EXPECT_TRUE(window->get_can_skip());
  EXPECT_FALSE(window->get_can_snooze());

  harness_.AdvanceTime(5s + 100ms);
  EXPECT_EQ(ToStdString(window->get_time_remaining()), "00:05");

  harness_.AdvanceTime(5s);
  EXPECT_FALSE(Controller().IsPreviewingBreak());
  EXPECT_FALSE(harness_.IsOverlayVisible());

  // It was no break: the timers went on, and nothing was counted or played.
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(60 - 15));
  EXPECT_EQ(Controller().GetShortBreakCount(), 0);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
  EXPECT_TRUE(harness_.GetSoundPlayer().GetPlayed().empty());

  // The preview did not use up the message.
  harness_.AdvanceToNextEvent();
  ASSERT_FALSE(Overlays().empty());
  EXPECT_EQ(ToStdString(Overlays()[0]->get_message()), config.short_break.messages[0]);
}

TEST_F(AppControllerTest, ButtonsAndAltF4CloseThePreview)
{
  harness_.Initialize(QuickConfig());
  const auto preview = [this]
  {
    Controller().OnPreviewBreak();
    harness_.Pump();
    EXPECT_TRUE(harness_.IsOverlayVisible());
    return Overlays().at(0);
  };

  preview()->invoke_close_preview_clicked();
  harness_.Pump();
  EXPECT_FALSE(harness_.IsOverlayVisible());

  preview()->invoke_skip_clicked();
  harness_.Pump();
  EXPECT_FALSE(harness_.IsOverlayVisible());

  preview()->window().dispatch_close_requested_event();
  harness_.Pump();
  EXPECT_FALSE(harness_.IsOverlayVisible());

  EXPECT_FALSE(Controller().IsPreviewingBreak());
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

TEST_F(AppControllerTest, PreviewWorksBeforeTheTimersAreStarted)
{
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);

  Controller().OnPreviewBreak();
  harness_.AdvanceTime(1s);

  EXPECT_TRUE(harness_.IsOverlayVisible());
  EXPECT_EQ(harness_.GetCurrentState(), State::kIdle);
}

TEST_F(AppControllerTest, PreviewShowsTheLongBreakWhenOnlyThatIsOn)
{
  auto config = TestHarness::DefaultTestConfig();
  config.short_break.enabled = false;
  harness_.Initialize(config);

  Controller().OnPreviewBreak();
  harness_.Pump();

  ASSERT_FALSE(Overlays().empty());
  EXPECT_EQ(ToStdString(Overlays()[0]->get_break_type()), "Long");
}

TEST_F(AppControllerTest, BreakThatIsDueReplacesThePreview)
{
  auto config = QuickConfig();
  config.overlay.opacity = 0.5f;
  harness_.Initialize(config);
  harness_.AdvanceTime(55s);

  Controller().OnPreviewBreak();
  harness_.AdvanceTime(5s + 200ms);

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_FALSE(Controller().IsPreviewingBreak());
  ASSERT_EQ(Overlays().size(), 1U);
  EXPECT_FALSE(Overlays()[0]->get_preview());
  EXPECT_FLOAT_EQ(Overlays()[0]->get_overlay_opacity(), 0.5f);

  // Its Skip button skips the break, and the preview's end does not close it.
  harness_.AdvanceTime(6s);
  EXPECT_TRUE(harness_.IsOverlayVisible());
  harness_.SimulateSkip();
  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
}

TEST_F(AppControllerTest, NoPreviewDuringABreak)
{
  harness_.Initialize(QuickConfig());
  Controller().OnBreakNow();
  harness_.Pump();

  Controller().OnPreviewBreak();
  harness_.Pump();

  EXPECT_FALSE(Controller().IsPreviewingBreak());
  ASSERT_FALSE(Overlays().empty());
  EXPECT_FALSE(Overlays()[0]->get_preview());
}

TEST_F(AppControllerTest, TimerTabCountsDownToTheLongBreakWhenShortBreaksAreOff)
{
  auto config = TestHarness::DefaultTestConfig();
  config.short_break.enabled = false;
  harness_.Initialize(config);
  EXPECT_TRUE(Window()->get_next_break_long());

  harness_.AdvanceTime(1s);
  EXPECT_TRUE(Window()->get_next_break_long());
  EXPECT_EQ(ToStdString(Window()->get_countdown_caption()), "Long break in");
  EXPECT_EQ(ToStdString(Window()->get_cycle_note()), "Short breaks are off");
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
  EXPECT_EQ(ToStdString(Window()->get_cycle_note()), "Short breaks are off");
}

// --- Timeline of the Timer tab ---

/// Without the pauses and resets of someone who is away.
AppConfig CycleConfig()
{
  AppConfig config = TestHarness::DefaultTestConfig();
  config.idle.enabled = false;
  return config;
}

TEST_F(AppControllerTest, TimelineShowsTheBreaksUntilTheLongOne)
{
  harness_.Initialize(CycleConfig());
  harness_.AdvanceTime(5min + 1s, 1s);

  EXPECT_EQ(ToStdString(Window()->get_countdown_caption()), "Short break in");
  EXPECT_EQ(ToStdString(Window()->get_countdown()), "14:59");
  EXPECT_EQ(ToStdString(Window()->get_clock()), "14:05");
  EXPECT_EQ(ToStdString(Window()->get_cycle_note()), "Long break in 55 min");
  const auto steps = Window()->get_cycle_steps();
  ASSERT_EQ(steps->row_count(), 3U);
  const auto next = *steps->row_data(0);
  EXPECT_EQ(ToStdString(next.time), "14:20");
  EXPECT_TRUE(next.next);
  EXPECT_FALSE(next.is_long);
  EXPECT_NEAR(next.fill, 0.25F, 0.01F);
  EXPECT_EQ(ToStdString(steps->row_data(1)->time), "14:40");
  EXPECT_EQ(ToStdString(steps->row_data(2)->time), "15:00");
  EXPECT_TRUE(steps->row_data(2)->is_long);
}

TEST_F(AppControllerTest, TimelineKeepsTheBreaksOfThisCycle)
{
  harness_.Initialize(CycleConfig());
  harness_.AdvanceTime(20min + 200ms, 100ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_EQ(ToStdString(Window()->get_countdown_caption()), "Break ends in");
  harness_.AdvanceTime(21s);
  harness_.AdvanceTime(20min + 200ms, 100ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  harness_.SimulateSkip();
  harness_.AdvanceTime(1s);

  auto steps = Window()->get_cycle_steps();
  ASSERT_EQ(steps->row_count(), 3U);
  EXPECT_TRUE(steps->row_data(0)->past);
  EXPECT_TRUE(steps->row_data(0)->taken);
  EXPECT_EQ(ToStdString(steps->row_data(0)->time), "14:20");
  EXPECT_TRUE(steps->row_data(1)->past);
  EXPECT_FALSE(steps->row_data(1)->taken) << "it was skipped";
  EXPECT_TRUE(steps->row_data(2)->next);
  EXPECT_TRUE(steps->row_data(2)->is_long);

  // After the long break, a new cycle starts.
  harness_.AdvanceTime(20min, 1s);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  harness_.AdvanceTime(5min + 2s, 1s);
  steps = Window()->get_cycle_steps();
  ASSERT_EQ(steps->row_count(), 3U);
  EXPECT_TRUE(steps->row_data(0)->next);
}

TEST_F(AppControllerTest, TimelineCountsTimeAwayAsABreak)
{
  auto config = TestHarness::DefaultTestConfig();
  config.idle.reset_short_threshold = Duration(6 * 60);
  harness_.Initialize(config);
  harness_.AdvanceTime(10min, 1s);

  harness_.SimulateIdle(6min + 1s);
  harness_.AdvanceTime(1s);

  const auto steps = Window()->get_cycle_steps();
  ASSERT_GT(steps->row_count(), 1U);
  EXPECT_TRUE(steps->row_data(0)->taken);
  EXPECT_TRUE(steps->row_data(1)->next);
}

TEST_F(AppControllerTest, TimelineHasNoTimesWhilePaused)
{
  harness_.Initialize(CycleConfig());
  harness_.AdvanceTime(1s);
  Controller().OnPause();
  harness_.AdvanceTime(1s);

  EXPECT_EQ(ToStdString(Window()->get_countdown_caption()), "Paused");
  const auto steps = Window()->get_cycle_steps();
  ASSERT_EQ(steps->row_count(), 3U);
  EXPECT_EQ(ToStdString(steps->row_data(0)->time), "");
}

TEST_F(AppControllerTest, TimerTabSaysThatABreakWaitsForTheEndOfTheCall)
{
  harness_.Initialize(QuickConfig());
  harness_.SetInCall(true);
  harness_.AdvanceTime(61s);

  EXPECT_EQ(ToStdString(Window()->get_countdown_caption()), "Short break after the call");
  EXPECT_EQ(ToStdString(Window()->get_cycle_steps()->row_data(0)->time), "");
}

// --- Postponing the next break ---

TEST_F(AppControllerTest, PostponingMovesTheNextBreakByTheSnoozeTime)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(20s);
  EXPECT_TRUE(Window()->get_postpone_allowed());
  EXPECT_EQ(ToStdString(Window()->get_postpone_label()), "+0:30 min");

  Window()->invoke_postpone_clicked();
  harness_.Pump();

  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(70));
  EXPECT_EQ(ToStdString(Window()->get_countdown()), "01:10");
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetShortSkippedCount(), 0);
}

TEST_F(AppControllerTest, PostponingRemovesTheToastAndAnnouncesTheBreakAgain)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(50s + 200ms);
  ASSERT_TRUE(harness_.GetNotificationManager().IsVisible(1));

  Controller().OnPostponeNextBreak();
  EXPECT_FALSE(harness_.GetNotificationManager().IsVisible(1));
  EXPECT_EQ(harness_.GetNotificationManager().GetShowCount(), 1);

  harness_.AdvanceTime(30s);
  EXPECT_EQ(harness_.GetNotificationManager().GetShowCount(), 2);
}

TEST_F(AppControllerTest, PostponingNeedsTheSettingAndRunningTimers)
{
  auto config = QuickConfig();
  config.overlay.allow_snooze = false;
  harness_.Initialize(config);
  EXPECT_FALSE(Window()->get_postpone_allowed());
  Controller().OnPostponeNextBreak();
  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(60));

  config.overlay.allow_snooze = true;
  harness_.UpdateConfig(config);
  Controller().OnPause();
  Controller().OnPostponeNextBreak();
  Controller().OnStart();
  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(60));

  Controller().OnBreakNow();
  harness_.AdvanceTime(1s);
  Controller().OnPostponeNextBreak();
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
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
  EXPECT_EQ(ToStdString(Window()->get_today_tracked_time()), "2 h");
}

TEST_F(AppControllerTest, TimerTabCardStartsAgainOnANewDay)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(71s);
  ASSERT_EQ(Window()->get_today_breaks_taken(), 1);

  harness_.SetToday(kSecondDay);
  harness_.AdvanceTime(1s);

  EXPECT_EQ(Window()->get_today_breaks_taken(), 0);
  EXPECT_EQ(Controller().GetUsageHistory().Day(TestHarness::kFirstDay).short_breaks, 1);
}

/// A history around TestHarness::kFirstDay, Tuesday 15 December 2026: breaks today, on Monday
/// with time tracked, and ten days earlier, in the week of 30 November.
UsageHistory StatisticsHistory()
{
  UsageHistory history;
  const std::chrono::year_month_day monday{std::chrono::year{2026}, std::chrono::December,
                                           std::chrono::day{14}};
  const std::chrono::year_month_day earlier{std::chrono::year{2026}, std::chrono::December,
                                            std::chrono::day{5}};
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, true);
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, true);
  history.RecordBreak(TestHarness::kFirstDay, BreakType::kShort, false);
  for (int i = 0; i < 4; ++i)
  {
    history.RecordBreak(monday, BreakType::kShort, true);
  }
  history.AddTrackedTime(monday, 90min);
  for (int i = 0; i < 5; ++i)
  {
    history.RecordBreak(earlier, BreakType::kLong, true);
  }
  return history;
}

/// The Statistics tab's title, with the dash between the days of a week.
std::string StatisticsTitle(const slint::ComponentHandle<MainWindow>& window)
{
  return ToStdString(window->get_statistics_summary().title);
}

const std::string kTitleDash = "\xE2\x80\x93";

TEST_F(AppControllerTest, StatisticsTabShowsTheCurrentWeek)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);

  const auto summary = Window()->get_statistics_summary();
  EXPECT_EQ(summary.period, 0);
  EXPECT_EQ(StatisticsTitle(Window()), "14" + kTitleDash + "20 Dec 2026");
  EXPECT_TRUE(summary.is_current);
  EXPECT_TRUE(summary.can_go_back);
  EXPECT_FALSE(summary.can_go_forward);
  EXPECT_EQ(summary.taken, 6);
  EXPECT_EQ(summary.skipped, 1);
  EXPECT_EQ(ToStdString(summary.tracked), "1 h 30 min");
  EXPECT_EQ(ToStdString(summary.daily_average), "1 h 30 min");
  EXPECT_EQ(summary.average_minutes, 90);
  EXPECT_EQ(summary.breaks_axis_max, 4);
  EXPECT_EQ(summary.time_axis_max, 240);
  EXPECT_EQ(summary.current_column, 1);
  EXPECT_TRUE(summary.has_history);

  const auto columns = Window()->get_statistics_columns();
  ASSERT_EQ(columns->row_count(), 7U);
  EXPECT_EQ(ToStdString(columns->row_data(0)->label), "Mon");
  EXPECT_EQ(ToStdString(columns->row_data(0)->date), "14 Dec");
  EXPECT_EQ(columns->row_data(0)->taken, 4);
  EXPECT_EQ(columns->row_data(0)->minutes, 90);
  EXPECT_EQ(columns->row_data(1)->taken, 2);
  EXPECT_TRUE(columns->row_data(2)->future);
  EXPECT_EQ(Window()->get_statistics_calendar_days()->row_count(), 0U);

  EXPECT_EQ(ToStdString(Window()->get_statistics_breaks_detail()),
            "Today: 2 breaks taken, 1 skipped");
  EXPECT_EQ(ToStdString(Window()->get_statistics_time_detail()), "Today: nothing tracked");
  EXPECT_EQ(ToStdString(Window()->get_statistics_all_time()),
            "Since 5 Dec 2026: 11 breaks taken, 1 skipped, 1 h 30 min tracked");
}

TEST_F(AppControllerTest, StatisticsTabSwitchesToTheMonthAndTheYear)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  harness_.Initialize(QuickConfig());

  Window()->invoke_statistics_period_selected(1);
  harness_.Pump();
  EXPECT_EQ(Window()->get_statistics_summary().period, 1);
  EXPECT_EQ(StatisticsTitle(Window()), "December 2026");
  EXPECT_EQ(Window()->get_statistics_summary().taken, 11);
  EXPECT_EQ(Window()->get_statistics_columns()->row_count(), 31U);

  Window()->invoke_statistics_period_selected(2);
  harness_.Pump();
  const auto summary = Window()->get_statistics_summary();
  EXPECT_EQ(StatisticsTitle(Window()), "2026");
  EXPECT_EQ(summary.average_minutes, 0) << "no daily average across monthly columns";
  EXPECT_EQ(summary.calendar_weeks, 53);
  EXPECT_EQ(summary.calendar_today, 351);
  EXPECT_EQ(Window()->get_statistics_columns()->row_count(), 12U);
  EXPECT_EQ(Window()->get_statistics_calendar_days()->row_count(), 371U);
  EXPECT_EQ(Window()->get_statistics_calendar_months()->row_count(), 12U);
  EXPECT_EQ(ToStdString(Window()->get_statistics_calendar_detail()),
            "Today: 2 breaks taken, 1 skipped, 0 min tracked");

  Window()->invoke_statistics_period_selected(0);
  harness_.Pump();
  EXPECT_EQ(Window()->get_statistics_columns()->row_count(), 7U);
  EXPECT_EQ(Window()->get_statistics_calendar_days()->row_count(), 0U);
}

TEST_F(AppControllerTest, StatisticsTabGoesBackAsFarAsTheHistory)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  harness_.Initialize(QuickConfig());

  Window()->invoke_statistics_previous_period();
  harness_.Pump();
  EXPECT_EQ(StatisticsTitle(Window()), "7" + kTitleDash + "13 Dec 2026");
  EXPECT_FALSE(Window()->get_statistics_summary().is_current);
  EXPECT_TRUE(Window()->get_statistics_summary().can_go_forward);
  EXPECT_EQ(Window()->get_statistics_summary().current_column, -1);

  Window()->invoke_statistics_previous_period();
  harness_.Pump();
  EXPECT_EQ(StatisticsTitle(Window()), "30 Nov " + kTitleDash + " 6 Dec 2026");
  EXPECT_EQ(Window()->get_statistics_summary().taken, 5);
  EXPECT_FALSE(Window()->get_statistics_summary().can_go_back) << "the history starts on 5 Dec";

  Window()->invoke_statistics_previous_period();
  harness_.Pump();
  EXPECT_EQ(StatisticsTitle(Window()), "30 Nov " + kTitleDash + " 6 Dec 2026");
}

TEST_F(AppControllerTest, StatisticsTabGoesForwardUpToTheCurrentPeriod)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  harness_.Initialize(QuickConfig());
  Window()->invoke_statistics_previous_period();
  Window()->invoke_statistics_previous_period();
  harness_.Pump();

  Window()->invoke_statistics_next_period();
  harness_.Pump();
  EXPECT_EQ(StatisticsTitle(Window()), "7" + kTitleDash + "13 Dec 2026");

  Window()->invoke_statistics_next_period();
  Window()->invoke_statistics_next_period();
  harness_.Pump();
  EXPECT_EQ(StatisticsTitle(Window()), "14" + kTitleDash + "20 Dec 2026");
  EXPECT_TRUE(Window()->get_statistics_summary().is_current);
}

TEST_F(AppControllerTest, StatisticsTabReturnsToTheCurrentPeriod)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  harness_.Initialize(QuickConfig());
  Window()->invoke_statistics_previous_period();
  Window()->invoke_statistics_previous_period();
  harness_.Pump();
  ASSERT_FALSE(Window()->get_statistics_summary().is_current);

  Window()->invoke_statistics_current_period();
  harness_.Pump();

  EXPECT_EQ(StatisticsTitle(Window()), "14" + kTitleDash + "20 Dec 2026");
  EXPECT_TRUE(Window()->get_statistics_summary().is_current);
}

TEST_F(AppControllerTest, StatisticsTabKeepsTheDateWhenThePeriodChanges)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  harness_.Initialize(QuickConfig());
  // The week of 30 November belongs to December by its Thursday.
  Window()->invoke_statistics_previous_period();
  Window()->invoke_statistics_previous_period();

  Window()->invoke_statistics_period_selected(1);
  harness_.Pump();

  EXPECT_EQ(StatisticsTitle(Window()), "December 2026");
}

TEST_F(AppControllerTest, StatisticsTabOpensAMonthOfTheYearAndAWeekOfTheMonth)
{
  harness_.Initialize(QuickConfig());
  Window()->invoke_statistics_period_selected(2);

  Window()->invoke_statistics_open_column(10);
  harness_.Pump();
  EXPECT_EQ(Window()->get_statistics_summary().period, 1);
  EXPECT_EQ(StatisticsTitle(Window()), "November 2026");

  Window()->invoke_statistics_open_column(4);
  harness_.Pump();
  EXPECT_EQ(Window()->get_statistics_summary().period, 0);
  EXPECT_EQ(StatisticsTitle(Window()), "2" + kTitleDash + "8 Nov 2026");

  Window()->invoke_statistics_open_column(3);
  harness_.Pump();
  EXPECT_EQ(StatisticsTitle(Window()), "2" + kTitleDash + "8 Nov 2026") << "a week opens nothing";
}

TEST_F(AppControllerTest, StatisticsTabOpensAWeekFromTheYearCalendar)
{
  harness_.Initialize(QuickConfig());
  Window()->invoke_statistics_period_selected(2);

  // Index 2 is 31 December 2025, in the calendar's first week but not in the year.
  Window()->invoke_statistics_open_calendar_day(2);
  harness_.Pump();
  EXPECT_EQ(Window()->get_statistics_summary().period, 2);

  // Index 93 is 1 April 2026, 93 days after Monday 29 December 2025.
  Window()->invoke_statistics_open_calendar_day(93);
  harness_.Pump();
  EXPECT_EQ(Window()->get_statistics_summary().period, 0);
  EXPECT_EQ(StatisticsTitle(Window()), "30 Mar " + kTitleDash + " 5 Apr 2026");
}

TEST_F(AppControllerTest, StatisticsTabOpensTheWeekOfACalendarDayThatIsClicked)
{
  harness_.Initialize(QuickConfig());
  Window()->window().set_size(slint::LogicalSize({560, 1300}));
  Window()->set_current_tab(1);
  Window()->invoke_statistics_period_selected(2);
  harness_.Pump();

  // Down the calendar's first week column, left of the charts' columns. Its first three days
  // belong to 2025 and take no click, so the first day that does is 1 January.
  // From below the tab headers, which a click would select.
  for (float y = 60; y < 1300 && Window()->get_statistics_summary().period == 2; y += 2)
  {
    const slint::LogicalPosition at({68, y});
    Window()->window().dispatch_pointer_move_event(at);
    Window()->window().dispatch_pointer_press_event(at, slint::PointerEventButton::Left);
    Window()->window().dispatch_pointer_release_event(at, slint::PointerEventButton::Left);
    harness_.Pump();
  }

  EXPECT_EQ(Window()->get_statistics_summary().period, 0);
  EXPECT_EQ(StatisticsTitle(Window()), "29 Dec 2025 " + kTitleDash + " 4 Jan 2026");
}

TEST_F(AppControllerTest, StatisticsTabCountsANewBreak)
{
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(Window()->get_statistics_summary().taken, 0);
  EXPECT_FALSE(Window()->get_statistics_summary().has_history);

  harness_.AdvanceTime(71s);

  EXPECT_EQ(Window()->get_statistics_summary().taken, 1);
  EXPECT_EQ(Window()->get_statistics_columns()->row_data(1)->taken, 1);
  EXPECT_EQ(Window()->get_statistics_columns()->row_data(1)->minutes, 1);
  EXPECT_TRUE(Window()->get_statistics_summary().has_history);
}

TEST_F(AppControllerTest, StatisticsTabMovesOnToANewDay)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(71s);

  harness_.SetToday(kSecondDay);
  harness_.AdvanceTime(1s);

  EXPECT_EQ(Window()->get_statistics_summary().current_column, 2);
  const auto columns = Window()->get_statistics_columns();
  EXPECT_EQ(columns->row_data(2)->taken, 0);
  EXPECT_FALSE(columns->row_data(2)->future);
  EXPECT_EQ(columns->row_data(1)->taken, 1);
  EXPECT_EQ(ToStdString(columns->row_data(1)->breaks_detail),
            "Yesterday: 1 break taken, 0 skipped");
}

TEST_F(AppControllerTest, ClearHistoryEmptiesTheTabAndTheTimerCard)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  harness_.Initialize(QuickConfig());
  ASSERT_EQ(Window()->get_today_breaks_taken(), 2);
  Window()->invoke_statistics_previous_period();

  Window()->invoke_statistics_clear_history();
  harness_.Pump();

  EXPECT_TRUE(Controller().GetUsageHistory().Entries().empty());
  EXPECT_EQ(Window()->get_today_breaks_taken(), 0);
  EXPECT_EQ(Window()->get_statistics_summary().taken, 0);
  EXPECT_FALSE(Window()->get_statistics_summary().has_history);
  EXPECT_TRUE(Window()->get_statistics_summary().is_current) << "back to the current week";
  EXPECT_EQ(ToStdString(Window()->get_statistics_all_time()), "No history yet.");
}

TEST_F(AppControllerTest, ClearedHistoryIsSavedAtTheNextTick)
{
  ASSERT_FALSE(SaveUsageHistory(harness_.GetStatisticsPath(), StatisticsHistory().ToJson()));
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);

  Window()->invoke_statistics_clear_history();
  harness_.AdvanceTime(100ms);

  EXPECT_TRUE(std::filesystem::exists(harness_.GetStatisticsPath()));
  EXPECT_TRUE(LoadUsageHistory(harness_.GetStatisticsPath()).Entries().empty());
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
  Window()->invoke_open_url(Window()->get_license_url());
  Window()->invoke_open_url(Window()->get_slint_url());

  EXPECT_THAT(
      harness_.GetUrlOpener().GetOpened(),
      ElementsAre("https://github.com/nurgalive/blinkbreak", "mailto:blinkbreak@nurgalive.com",
                  "https://www.gnu.org/licenses/gpl-3.0.html", "https://slint.dev"));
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

// --- Pauses ---

TEST_F(AppControllerTest, TrayTooltipSaysThatTheTimersArePaused)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(1s);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause"));
  harness_.AdvanceTime(1s);

  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Paused");
}

TEST_F(AppControllerTest, ChangingASettingWhilePausedKeepsTheStatusAndTheCountdown)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(20s);
  Controller().OnPause();

  auto config = harness_.GetConfig();
  config.overlay.allow_skip = false;
  harness_.UpdateConfig(config);

  EXPECT_EQ(ToStdString(Window()->get_status_text()), "Paused");
  EXPECT_EQ(ToStdString(Window()->get_time_until_short()), "00:40");
  EXPECT_NEAR(Window()->get_cycle_steps()->row_data(0)->fill, 1.0F / 3.0F, 0.01F);

  // A new interval starts over, and shows that at once.
  config.short_break.interval = Duration(120);
  harness_.UpdateConfig(config);
  EXPECT_EQ(ToStdString(Window()->get_status_text()), "Paused");
  EXPECT_EQ(ToStdString(Window()->get_time_until_short()), "02:00");
}

// Start in the tray can be faster than the idle detector, which looks twice a second.
TEST_F(AppControllerTest, ActivityDoesNotEndAPauseThatFollowsAnIdlePause)
{
  harness_.Initialize(QuickConfig());
  harness_.SimulateIdle(5min + 1s);
  ASSERT_TRUE(harness_.IsPausedByIdle());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Start"));
  EXPECT_FALSE(harness_.IsPausedByIdle());
  harness_.SimulateActivity();
  ASSERT_EQ(harness_.GetCurrentState(), State::kRunning);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause"));
  harness_.SimulateIdle(5min + 1s);
  harness_.SimulateActivity();

  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
}

TEST_F(AppControllerTest, TimersWaitWhenTheUserLeftDuringTheBreak)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);

  harness_.SimulateIdle(5min + 1s);
  harness_.AdvanceTime(11s);
  EXPECT_TRUE(harness_.IsPausedByIdle());
  EXPECT_EQ(Controller().GetShortBreakCount(), 1);

  harness_.AdvanceTime(5min);
  EXPECT_FALSE(harness_.IsBreakActive()) << "there is nobody to take another break";

  harness_.SimulateActivity();
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

TEST_F(AppControllerTest, IdleTimeDuringAManualPauseIsNoBreak)
{
  harness_.Initialize(TestHarness::DefaultTestConfig());
  harness_.AdvanceTime(5min, 1s);
  Controller().OnPause();

  harness_.SimulateIdle(25min);
  harness_.AdvanceTime(1s + 200ms);  // The update after the one that resets the timer.

  EXPECT_EQ(Controller().GetStatusText(), "Paused");
  EXPECT_EQ(Controller().GetShortIdleSkippedCount(), 0);
  EXPECT_EQ(Controller().GetUsageHistory().Totals().breaks_taken, 0);
  // The user has rested all the same, so the next break is a whole interval away.
  EXPECT_EQ(ToStdString(Window()->get_time_until_short()), "20:00");
}

TEST_F(AppControllerTest, TimedPauseEndsByItself)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(20s);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_EQ(Controller().GetStatusText(), "Paused until 14:30");
  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Paused until 14:30");
  EXPECT_EQ(ToStdString(Window()->get_status_text()), "Paused until 14:30");

  harness_.AdvanceTime(29min + 50s, 1s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  harness_.AdvanceTime(11s, 1s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetPauseEnd(), std::nullopt);
  // The timers go on where they stopped.
  EXPECT_NEAR(static_cast<double>(harness_.GetTimeUntilBreak()->count()), 40.0, 2.0);
}

TEST_F(AppControllerTest, PauseUntilTomorrowEndsInTheMorning)
{
  harness_.Initialize(QuickConfig());

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause until tomorrow (06:00)"));

  // The test starts at 14:00.
  EXPECT_EQ(*Controller().GetPauseEnd() - harness_.GetNow(), 16h);
  EXPECT_EQ(Controller().GetStatusText(), "Paused until 06:00");
}

TEST_F(AppControllerTest, PauseUntilTomorrowAfterMidnightEndsTheSameMorning)
{
  harness_.Initialize(QuickConfig());
  harness_.SetTimeOfDay(1h);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause until tomorrow (06:00)"));

  EXPECT_EQ(*Controller().GetPauseEnd() - harness_.GetNow(), 5h);
}

TEST_F(AppControllerTest, SettingsTabChangesWhenTomorrowStarts)
{
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(ToStdString(Window()->get_tomorrow_starts_at()), "06:00");

  Window()->set_tomorrow_starts_at("4:30");
  Window()->invoke_settings_changed();
  EXPECT_EQ(ToStdString(Window()->get_tomorrow_starts_at()), "04:30");
  EXPECT_EQ(harness_.GetConfig().pause.tomorrow_starts_at, "04:30");
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause until tomorrow (04:30)"));
  EXPECT_EQ(*Controller().GetPauseEnd() - harness_.GetNow(), 14h + 30min);

  Window()->set_tomorrow_starts_at("late");
  Window()->invoke_settings_changed();
  EXPECT_FALSE(ToStdString(Window()->get_tomorrow_starts_at_error()).empty());
  EXPECT_EQ(harness_.GetConfig().pause.tomorrow_starts_at, "04:30");
}

TEST_F(AppControllerTest, EndOfATimedPauseDoesNotEndALaterPause)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Start"));
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause"));

  harness_.AdvanceTime(40min, 1s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_EQ(Controller().GetStatusText(), "Paused");
}

TEST_F(AppControllerTest, TimedPauseCanBeChosenDuringAPause)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause"));

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));
  EXPECT_EQ(Controller().GetStatusText(), "Paused until 14:30");
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 1 hour"));
  EXPECT_EQ(Controller().GetStatusText(), "Paused until 15:00");

  harness_.AdvanceTime(31min, 1s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
}

TEST_F(AppControllerTest, TimedPauseChosenDuringAnIdlePauseIsNotEndedByActivity)
{
  harness_.Initialize(QuickConfig());
  harness_.SimulateIdle(5min + 1s);
  ASSERT_TRUE(harness_.IsPausedByIdle());

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 1 hour"));
  harness_.SimulateActivity();

  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
}

TEST_F(AppControllerTest, TimedPauseThatEndsWhileTheUserIsAwayWaitsForThem)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));
  harness_.SimulateIdle(5min + 1s);

  harness_.AdvanceTime(35min, 1s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_TRUE(harness_.IsPausedByIdle());

  harness_.SimulateActivity();
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

TEST_F(AppControllerTest, TimedPauseNeedsStartedTimersAndNoBreak)
{
  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);
  EXPECT_FALSE(harness_.GetTrayIcon().IsMenuItemEnabled("Pause for 1 hour"));
  Controller().OnTimedPause(TimedPause::kOneHour);
  EXPECT_EQ(harness_.GetCurrentState(), State::kIdle);
  EXPECT_EQ(Controller().GetPauseEnd(), std::nullopt);

  Controller().OnStart();
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_FALSE(harness_.GetTrayIcon().IsMenuItemEnabled("Pause for 1 hour"));
  Controller().OnTimedPause(TimedPause::kOneHour);
  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_EQ(Controller().GetPauseEnd(), std::nullopt);
}

TEST_F(AppControllerTest, TimedPauseSurvivesARestart)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause until tomorrow (06:00)"));
  harness_.AdvanceTime(1h, 1s);

  harness_.Initialize(QuickConfig());

  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  EXPECT_FALSE(harness_.IsPausedByIdle());
  EXPECT_EQ(*Controller().GetPauseEnd() - harness_.GetNow(), 15h);
  EXPECT_EQ(Controller().GetStatusText(), "Paused until 06:00");
  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Paused until 06:00");

  harness_.AdvanceTime(15h - 1s, 1min);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  harness_.AdvanceTime(2s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

TEST_F(AppControllerTest, TimedPauseSurvivesSeveralRestartsWithoutStatistics)
{
  auto config = QuickConfig();
  config.statistics.enabled = false;
  harness_.Initialize(config);
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 1 hour"));

  harness_.Initialize(config);
  harness_.Initialize(config);

  EXPECT_EQ(Controller().GetStatusText(), "Paused until 15:00");
  EXPECT_FALSE(std::filesystem::exists(harness_.GetStatisticsPath()));
}

TEST_F(AppControllerTest, TimedPauseThatEndedWhileTheAppWasClosedIsOver)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));
  harness_.SetTimeOfDay(14h + 30min);

  harness_.Initialize(QuickConfig());

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetPauseEnd(), std::nullopt);
  EXPECT_EQ(LoadSavedState(harness_.GetSavedStatePath()), SavedState{});
}

TEST_F(AppControllerTest, TimedPauseThatTheUserEndedDoesNotComeBack)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 1 hour"));
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Start"));
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 1 hour"));
  Controller().OnReset();
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

/// @test Only a pause with an end goes on. Breaks would otherwise stay away unnoticed.
TEST_F(AppControllerTest, PauseWithoutAnEndDoesNotSurviveARestart)
{
  harness_.Initialize(QuickConfig());
  Controller().OnPause();

  harness_.Initialize(QuickConfig());

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_FALSE(std::filesystem::exists(harness_.GetSavedStatePath()));
}

/// @test Without auto-start, the timers wait for the user, so the end of a pause must not start
/// them.
TEST_F(AppControllerTest, TimedPauseIsDroppedWhenTheTimersDoNotStartWithTheApp)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));

  auto config = QuickConfig();
  config.auto_start = false;
  harness_.Initialize(config);
  EXPECT_EQ(Controller().GetStatusText(), "Not started");
  harness_.AdvanceTime(31min, 1s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kIdle);
  EXPECT_EQ(LoadSavedState(harness_.GetSavedStatePath()), SavedState{});
}

TEST_F(AppControllerTest, RestoredPauseThatEndsWhileTheUserIsAwayWaitsForThem)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 30 minutes"));
  harness_.Initialize(QuickConfig());
  harness_.SimulateIdle(5min + 1s);

  harness_.AdvanceTime(31min, 1s);
  EXPECT_TRUE(harness_.IsPausedByIdle());

  harness_.SimulateActivity();
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

TEST_F(AppControllerTest, BrokenSavedStateStartsTheTimers)
{
  std::ofstream(harness_.GetSavedStatePath()) << "not json";
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);

  // The next timed pause replaces the file.
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause for 1 hour"));
  harness_.Initialize(QuickConfig());
  EXPECT_EQ(Controller().GetStatusText(), "Paused until 15:00");
}

TEST_F(AppControllerTest, TrayStartsABreakNow)
{
  harness_.Initialize(QuickConfig());

  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Break now"));
  harness_.Pump();

  EXPECT_EQ(harness_.GetCurrentState(), State::kBreakActive);
  EXPECT_TRUE(harness_.IsOverlayVisible());
  harness_.AdvanceTime(100ms);
  EXPECT_FALSE(harness_.GetTrayIcon().IsMenuItemEnabled("Break now"));
}

TEST_F(AppControllerTest, TrayOffersNoBreakWhileBothBreakTypesAreOff)
{
  auto config = QuickConfig();
  config.short_break.enabled = false;
  harness_.Initialize(config);

  EXPECT_FALSE(harness_.GetTrayIcon().IsMenuItemEnabled("Break now"));
  EXPECT_FALSE(harness_.GetTrayIcon().IsMenuItemEnabled("Skip next break"));
  EXPECT_THAT(harness_.GetTrayIcon().GetMenuTexts(), Contains("Breaks are off"));
  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Breaks are off");
}

// --- Sleep ---

TEST_F(AppControllerTest, SleepIsNeitherScreenTimeNorProgressTowardsABreak)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(20s);

  harness_.SimulateSleep(5min);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(40));
  EXPECT_EQ(Controller().GetUsageHistory().Totals().tracked_seconds, 20);
}

TEST_F(AppControllerTest, LongSleepCountsLikeIdleTime)
{
  harness_.Initialize(TestHarness::DefaultTestConfig());
  harness_.AdvanceTime(15min, 1s);

  harness_.SimulateSleep(8h);
  harness_.AdvanceTime(1s);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetStatusText(), "Running");
  EXPECT_NEAR(static_cast<double>(harness_.GetTimeUntilBreak()->count()), 20.0 * 60, 2.0);
  const UsageTotals totals = Controller().GetUsageHistory().Totals();
  EXPECT_EQ(totals.breaks_taken, 2);
  EXPECT_LT(totals.tracked_seconds, 16 * 60);

  // The next idle time counts as well.
  harness_.SimulateIdle(21min);
  harness_.AdvanceTime(200ms);
  EXPECT_EQ(Controller().GetUsageHistory().Totals().breaks_taken, 4);
}

// The first look at the idle time after waking up can come before any input.
TEST_F(AppControllerTest, SleepIsNotCountedAgainAsIdleTime)
{
  harness_.Initialize(TestHarness::DefaultTestConfig());
  harness_.GetIdleDetector().AdvanceIdleTime(8h);
  harness_.SimulateSleep(8h);

  harness_.GetIdleDetector().TriggerIdleCallback();
  harness_.AdvanceTime(200ms);
  EXPECT_TRUE(harness_.IsPausedByIdle());
  EXPECT_EQ(Controller().GetStatusText(), "Idle - Breaks reset");

  EXPECT_EQ(Controller().GetUsageHistory().Totals().breaks_taken, 2);
}

TEST_F(AppControllerTest, SleepEndsABreakWithoutASound)
{
  auto config = QuickConfig();
  config.sound.enabled = true;
  harness_.Initialize(config);
  harness_.AdvanceTime(60s + 200ms);
  ASSERT_EQ(harness_.GetCurrentState(), State::kBreakActive);

  harness_.SimulateSleep(1h);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_FALSE(harness_.IsOverlayVisible());
  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(60));
  EXPECT_TRUE(harness_.GetSoundPlayer().GetPlayed().empty());
}

TEST_F(AppControllerTest, TimedPauseThatEndedDuringSleepIsOverAfterIt)
{
  harness_.Initialize(QuickConfig());
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Pause until tomorrow (06:00)"));

  harness_.SimulateSleep(15h);
  EXPECT_EQ(harness_.GetCurrentState(), State::kPaused);
  harness_.SimulateSleep(2h);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
}

// --- Sound ---

TEST_F(AppControllerTest, SoundIsOffByDefault)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(75s);

  EXPECT_EQ(Controller().GetShortBreakCount(), 1);
  EXPECT_TRUE(harness_.GetSoundPlayer().GetPlayed().empty());
}

TEST_F(AppControllerTest, ChosenSoundPlaysOnceWhenABreakEnds)
{
  auto config = QuickConfig();
  config.sound.enabled = true;
  config.sound.break_end = "bowl";
  harness_.Initialize(config);

  harness_.AdvanceTime(65s);
  EXPECT_TRUE(harness_.GetSoundPlayer().GetPlayed().empty()) << "the break is not over yet";
  harness_.AdvanceTime(10s);

  EXPECT_THAT(harness_.GetSoundPlayer().GetPlayed(), ElementsAre("bowl"));
}

TEST_F(AppControllerTest, NoSoundAfterASkippedSnoozedOrSuppressedBreak)
{
  auto config = QuickConfig();
  config.sound.enabled = true;
  harness_.Initialize(config);

  harness_.AdvanceTime(60s + 200ms);
  harness_.SimulateSkip();
  harness_.AdvanceTime(60s + 200ms);
  harness_.SimulateSnooze();
  harness_.AdvanceTime(1s);
  harness_.SetDndActive(true);
  harness_.AdvanceTime(75s);

  const auto stats = harness_.GetStats();
  EXPECT_EQ(stats.breaks_skipped, 1);
  EXPECT_EQ(stats.breaks_snoozed, 1);
  EXPECT_GE(stats.dnd_suppressions, 1);
  EXPECT_TRUE(harness_.GetSoundPlayer().GetPlayed().empty());
}

TEST_F(AppControllerTest, SettingsTabPlaysAndSavesTheChosenSound)
{
  harness_.Initialize(QuickConfig());
  ASSERT_EQ(Window()->get_sound_names()->row_count(), 5U);
  EXPECT_EQ(ToStdString(*Window()->get_sound_names()->row_data(1)), "Bell");
  EXPECT_FALSE(Window()->get_sound_enabled());

  Window()->set_sound_enabled(true);
  Window()->set_sound_index(1);
  Window()->invoke_settings_changed();
  Window()->invoke_preview_sound();

  EXPECT_THAT(harness_.GetSoundPlayer().GetPlayed(), ElementsAre("bell"));
  const auto saved = ConfigManager().Load(harness_.GetConfigPath());
  ASSERT_TRUE(saved.has_value());
  EXPECT_TRUE(saved->sound.enabled);
  EXPECT_EQ(saved->sound.break_end, "bell");
}

// --- Messages ---

/// The messages that the fields of the settings tab show.
std::vector<std::string> Shown(const std::shared_ptr<slint::Model<slint::SharedString>>& model)
{
  std::vector<std::string> messages;
  for (std::size_t row = 0; row < model->row_count(); ++row)
  {
    messages.push_back(ToStdString(*model->row_data(row)));
  }
  return messages;
}

TEST_F(AppControllerTest, AnEditedMessageIsSavedAndTheNextBreakShowsIt)
{
  harness_.Initialize(QuickConfig());
  EXPECT_THAT(Shown(Window()->get_short_messages()),
              ElementsAre("Look away from the screen", "Blink your eyes"));
  harness_.AdvanceTime(20s);

  Window()->invoke_edit_message(false, 0, "  Breathe in and out ");

  EXPECT_THAT(harness_.GetConfig().short_break.messages,
              ElementsAre("Breathe in and out", "Blink your eyes"));
  EXPECT_THAT(Shown(Window()->get_short_messages()),
              ElementsAre("Breathe in and out", "Blink your eyes"));
  EXPECT_EQ(harness_.GetTimeUntilBreak(), Duration(40)) << "the timers go on";

  harness_.AdvanceTime(41s);
  ASSERT_FALSE(Overlays().empty());
  EXPECT_EQ(ToStdString(Overlays().front()->get_message()), "Breathe in and out");
}

TEST_F(AppControllerTest, MessagesCanBeAddedAndRemoved)
{
  harness_.Initialize(QuickConfig());

  EXPECT_TRUE(Window()->invoke_add_message(false, "Roll your shoulders"));
  Window()->invoke_remove_message(false, 0);

  EXPECT_THAT(harness_.GetConfig().short_break.messages,
              ElementsAre("Blink your eyes", "Roll your shoulders"));
  EXPECT_THAT(Shown(Window()->get_short_messages()),
              ElementsAre("Blink your eyes", "Roll your shoulders"));
  EXPECT_EQ(harness_.GetConfig().long_break.messages, QuickConfig().long_break.messages);
}

TEST_F(AppControllerTest, UndoTakesBackOneMessageChangeAfterTheOther)
{
  harness_.Initialize(QuickConfig());
  const auto original = QuickConfig().short_break.messages;
  EXPECT_FALSE(Window()->get_short_messages_can_undo());

  Window()->invoke_edit_message(false, 1, "Close your eyes");
  const auto edited = harness_.GetConfig().short_break.messages;
  Window()->invoke_remove_message(false, 0);
  const auto removed = harness_.GetConfig().short_break.messages;
  Window()->invoke_restore_messages(false);
  EXPECT_EQ(harness_.GetConfig().short_break.messages,
            ConfigManager::GetDefault().short_break.messages);
  EXPECT_TRUE(Window()->get_short_messages_can_undo());
  EXPECT_FALSE(Window()->get_long_messages_can_undo()) << "each break type has its own changes";

  for (const auto& expected : {removed, edited, original})
  {
    Window()->invoke_undo_messages(false);
    EXPECT_EQ(harness_.GetConfig().short_break.messages, expected);
    EXPECT_EQ(Shown(Window()->get_short_messages()), expected);
  }
  EXPECT_FALSE(Window()->get_short_messages_can_undo());

  Window()->invoke_undo_messages(false);
  EXPECT_EQ(harness_.GetConfig().short_break.messages, original);
}

// Every field commits when it loses the focus, also when nothing was typed.
TEST_F(AppControllerTest, VisitingAMessageFieldIsNoChangeToTakeBack)
{
  harness_.Initialize(QuickConfig());

  Window()->invoke_edit_message(false, 0, "Look away from the screen");
  EXPECT_TRUE(Window()->invoke_add_message(false, "  "));

  EXPECT_FALSE(Window()->get_short_messages_can_undo());
  EXPECT_EQ(harness_.GetConfig().short_break.messages, QuickConfig().short_break.messages);
}

TEST_F(AppControllerTest, SettingsTabNeedsAtLeastOneMessage)
{
  harness_.Initialize(QuickConfig());
  Window()->invoke_remove_message(false, 0);

  Window()->invoke_edit_message(false, 0, " ");

  EXPECT_FALSE(ToStdString(Window()->get_short_messages_error()).empty());
  EXPECT_TRUE(ToStdString(Window()->get_long_messages_error()).empty());
  EXPECT_THAT(harness_.GetConfig().short_break.messages, ElementsAre("Blink your eyes"));

  Window()->invoke_edit_message(false, 0, "Blink");
  EXPECT_TRUE(ToStdString(Window()->get_short_messages_error()).empty());
}

TEST_F(AppControllerTest, AMessageThatIsTooLongIsNotAdded)
{
  harness_.Initialize(QuickConfig());

  EXPECT_FALSE(Window()->invoke_add_message(true, slint::SharedString(std::string(201, 'x'))));

  EXPECT_FALSE(ToStdString(Window()->get_long_messages_error()).empty());
  EXPECT_EQ(harness_.GetConfig().long_break.messages, QuickConfig().long_break.messages);
}

// A number that is not finished yet must not keep the messages from being saved, or be lost.
TEST_F(AppControllerTest, MessagesAreSavedWhileAnotherFieldIsInvalid)
{
  harness_.Initialize(QuickConfig());
  Window()->set_short_interval_minutes("abc");
  Window()->invoke_settings_changed();

  EXPECT_TRUE(Window()->invoke_add_message(true, "Open a window"));

  EXPECT_THAT(harness_.GetConfig().long_break.messages, Contains("Open a window"));
  EXPECT_EQ(ToStdString(Window()->get_short_interval_minutes()), "abc");
  EXPECT_FALSE(ToStdString(Window()->get_short_interval_error()).empty());
}

TEST_F(AppControllerTest, RestoreDefaultsBringsTheMessagesOfOneBreakTypeBack)
{
  harness_.Initialize(QuickConfig());
  const auto defaults = ConfigManager::GetDefault();

  Window()->invoke_restore_messages(true);

  EXPECT_EQ(harness_.GetConfig().long_break.messages, defaults.long_break.messages);
  EXPECT_EQ(harness_.GetConfig().short_break.messages, QuickConfig().short_break.messages);

  Window()->invoke_restore_messages(false);
  EXPECT_EQ(harness_.GetConfig().short_break.messages, defaults.short_break.messages);
}

// --- Apps to ignore during calls ---

/// The rows of the list, such as "obs64.exe ignored in use".
std::vector<std::string> ShownCallApps(const slint::ComponentHandle<MainWindow>& window)
{
  std::vector<std::string> rows;
  const auto model = window->get_call_apps();
  for (std::size_t row = 0; row < model->row_count(); ++row)
  {
    const auto app = *model->row_data(row);
    rows.push_back(ToStdString(app.name) + (app.ignored ? " ignored" : "") +
                   (app.in_use ? " in use" : ""));
  }
  return rows;
}

/// Moves the switch of a row, as a click does.
void ToggleCallApp(const slint::ComponentHandle<MainWindow>& window, std::size_t row)
{
  const auto model = window->get_call_apps();
  auto app = *model->row_data(row);
  app.ignored = !app.ignored;
  model->set_row_data(row, app);
  window->invoke_call_app_toggled(static_cast<int>(row));
}

TEST_F(AppControllerTest, TheAppsThatUseTheMicrophoneCanBeIgnored)
{
  harness_.Initialize(QuickConfig());
  EXPECT_TRUE(ShownCallApps(Window()).empty());
  Window()->set_current_tab(2);
  harness_.SetDeviceApps(
      {{.id = "zoom.exe"}, {.id = "obs64.exe", .in_use = true}, {.id = "MSTeams_8wekyb3d8bbwe"}});
  harness_.AdvanceTime(1s);
  EXPECT_THAT(ShownCallApps(Window()), ElementsAre("MSTeams", "obs64.exe in use", "zoom.exe"));

  ToggleCallApp(Window(), 1);
  EXPECT_THAT(harness_.GetConfig().notification.calls_ignored_apps, ElementsAre("obs64.exe"));
  EXPECT_THAT(ShownCallApps(Window()),
              ElementsAre("MSTeams", "obs64.exe ignored in use", "zoom.exe"));
  const auto saved = ConfigManager().Load(harness_.GetConfigPath());
  ASSERT_TRUE(saved.has_value());
  EXPECT_THAT(saved->notification.calls_ignored_apps, ElementsAre("obs64.exe"));

  ToggleCallApp(Window(), 0);
  ToggleCallApp(Window(), 1);
  EXPECT_THAT(harness_.GetConfig().notification.calls_ignored_apps,
              ElementsAre("MSTeams_8wekyb3d8bbwe"));
}

// Windows forgets an app, or it was used long ago. Turning its switch off must not take the row
// away under the mouse.
TEST_F(AppControllerTest, AnIgnoredAppStaysInTheListWithoutARecord)
{
  auto config = QuickConfig();
  config.notification.calls_ignored_apps = {"Recorder.exe"};
  harness_.Initialize(config);
  EXPECT_THAT(ShownCallApps(Window()), ElementsAre("Recorder.exe ignored"));

  Window()->set_current_tab(2);
  harness_.SetDeviceApps({{.id = "recorder.exe", .in_use = true}});
  harness_.AdvanceTime(1s);
  EXPECT_THAT(ShownCallApps(Window()), ElementsAre("Recorder.exe ignored in use"));

  harness_.SetDeviceApps({});
  ToggleCallApp(Window(), 0);
  harness_.AdvanceTime(1s);
  EXPECT_THAT(ShownCallApps(Window()), ElementsAre("Recorder.exe"));
  EXPECT_TRUE(harness_.GetConfig().notification.calls_ignored_apps.empty());
}

// --- Updates of the window and the tray ---

// Each one wakes the event loop, which costs far more than the update itself.
TEST_F(AppControllerTest, TheWindowIsOnlyUpdatedWhenATimeOnItChanges)
{
  auto config = QuickConfig();
  config.long_break.enabled = false;
  harness_.Initialize(config);
  harness_.AdvanceTime(5s);
  const auto updates_in = [this](std::chrono::seconds duration)
  {
    const int before = PendingUiTaskCount();
    for (int tick = 0; tick < duration / 100ms; ++tick)
    {
      Controller().Tick(100ms);
    }
    const int updates = PendingUiTaskCount() - before;
    harness_.Pump();
    return updates;
  };

  EXPECT_EQ(updates_in(10s), 10);
  EXPECT_EQ(ToStdString(Window()->get_time_until_short()), "00:45");

  Window()->invoke_pause_clicked();
  harness_.Pump();
  EXPECT_LE(updates_in(10s), 11) << "for what depends on the clock";

  Window()->invoke_preview_break();
  harness_.Pump();
  EXPECT_EQ(updates_in(1s), 10) << "a preview counts down by the clock";
}

// --- Statistics turned off ---

TEST_F(AppControllerTest, NothingIsRecordedWhileStatisticsAreOff)
{
  auto config = TestHarness::DefaultTestConfig();
  config.statistics.enabled = false;
  harness_.SetStatisticsSaveInterval(0ms);
  harness_.Initialize(config);
  EXPECT_TRUE(Window()->get_statistics_off());

  harness_.AdvanceTime(21min, 1s);  // One short break.
  EXPECT_EQ(Controller().GetShortBreakCount(), 1);
  harness_.SimulateIdle(25min);
  harness_.AdvanceTime(1s);
  harness_.SimulateActivity();
  harness_.SimulateSleep(1h);
  harness_.AdvanceTime(1s);
  Controller().Stop();

  EXPECT_TRUE(Controller().GetUsageHistory().Entries().empty());
  EXPECT_FALSE(std::filesystem::exists(harness_.GetStatisticsPath()));
}

TEST_F(AppControllerTest, TurningStatisticsOffKeepsTheHistoryUntilItIsCleared)
{
  harness_.Initialize(QuickConfig());
  harness_.AdvanceTime(75s);
  const auto before = Controller().GetUsageHistory().Totals();
  ASSERT_EQ(before.breaks_taken, 1);

  Window()->set_statistics_enabled(false);
  Window()->invoke_settings_changed();
  EXPECT_FALSE(harness_.GetConfig().statistics.enabled);
  EXPECT_TRUE(Window()->get_statistics_off());
  harness_.AdvanceTime(75s);
  EXPECT_EQ(Controller().GetUsageHistory().Totals(), before);
  Controller().Stop();
  EXPECT_EQ(LoadUsageHistory(harness_.GetStatisticsPath()).Totals(), before);

  EXPECT_TRUE(Window()->get_statistics_summary().has_history);
  Window()->invoke_statistics_clear_history();
  harness_.AdvanceTime(200ms);
  EXPECT_TRUE(LoadUsageHistory(harness_.GetStatisticsPath()).Entries().empty());
}

TEST_F(AppControllerTest, TurningStatisticsOnRecordsAgain)
{
  auto config = QuickConfig();
  config.statistics.enabled = false;
  harness_.Initialize(config);
  harness_.AdvanceTime(30s);

  Window()->set_statistics_enabled(true);
  Window()->invoke_settings_changed();
  harness_.AdvanceTime(10s);

  EXPECT_FALSE(Window()->get_statistics_off());
  EXPECT_EQ(Controller().GetUsageHistory().Totals().tracked_seconds, 10);
}

// --- Config files with problems ---

TEST_F(AppControllerTest, UnknownSettingInTheConfigFileKeepsTheOthers)
{
  harness_.InitializeFromConfigText(
      R"({"short_break": {"interval_seconds": 900}, "from_a_newer_version": true})");

  EXPECT_EQ(harness_.GetConfig().short_break.interval, Duration(900));
  EXPECT_TRUE(ToStdString(Window()->get_validation_error()).empty());
}

TEST_F(AppControllerTest, InvalidSettingGetsItsDefaultAndTheUserIsTold)
{
  const std::string text =
      R"({"short_break": {"interval_seconds": 900, "messages": []}, "auto_start": true})";
  harness_.InitializeFromConfigText(text);

  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(harness_.GetConfig().short_break.interval, Duration(900));
  EXPECT_EQ(harness_.GetConfig().short_break.messages,
            ConfigManager::GetDefault().short_break.messages);
  EXPECT_THAT(ToStdString(Window()->get_validation_error()), HasSubstr("short_break.messages"));

  auto copy = harness_.GetConfigPath();
  copy += ".broken";
  std::ifstream file(copy);
  EXPECT_EQ(std::string(std::istreambuf_iterator<char>(file), {}), text);

  // The note stays until the file is written again.
  Window()->invoke_settings_changed();
  EXPECT_FALSE(ToStdString(Window()->get_validation_error()).empty());
  Window()->set_overlay_allow_skip(false);
  Window()->invoke_settings_changed();
  EXPECT_TRUE(ToStdString(Window()->get_validation_error()).empty());
}

TEST_F(AppControllerTest, UnreadableConfigFileIsKeptAndTheDefaultsAreUsed)
{
  harness_.InitializeFromConfigText("{ this is not JSON");

  EXPECT_EQ(harness_.GetConfig(), ConfigManager::GetDefault());
  EXPECT_FALSE(ToStdString(Window()->get_validation_error()).empty());
  auto copy = harness_.GetConfigPath();
  copy += ".broken";
  EXPECT_TRUE(std::filesystem::exists(copy));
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
