// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_call_integration.cpp
/// @brief Integration tests for holding breaks back during calls.

#include <gtest/gtest.h>

#include "test_harness.hpp"

namespace blinkbreak::testing
{

using namespace std::chrono_literals;

/// Short breaks of 5 s every 2 minutes and long ones of 20 s every 10 minutes, with a warning 10 s
/// before each.
class CallIntegrationTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    AppConfig config = TestHarness::DefaultTestConfig();
    config.short_break.interval = Duration(120);
    config.short_break.duration = Duration(5);
    config.long_break.interval = Duration(600);
    config.long_break.duration = Duration(20);
    config.notification.enabled = true;
    config.notification.warning_time = Duration(10);
    harness_.Initialize(config);
  }

  [[nodiscard]] AppController& Controller() { return harness_.GetController(); }

  TestHarness harness_;
};

TEST_F(CallIntegrationTest, ABreakWaitsForTheEndOfTheCall)
{
  harness_.AdvanceTime(60s);
  harness_.SetInCall(true);
  harness_.AdvanceTime(40s);
  EXPECT_EQ(Controller().GetStatusText(), "Running") << "no break is due yet";
  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Short break in 00:20");

  harness_.AdvanceTime(200s);
  EXPECT_FALSE(harness_.IsBreakActive());
  EXPECT_EQ(harness_.GetCurrentState(), State::kRunning);
  EXPECT_EQ(Controller().GetStatusText(), "Short break after the call");
  EXPECT_EQ(harness_.GetTrayIcon().GetTooltip(), "BlinkBreak - Short break after the call");
  EXPECT_EQ(harness_.GetStats().notifications_shown, 0);
  EXPECT_EQ(harness_.GetStats().dnd_suppressions, 0);

  harness_.SetInCall(false);
  harness_.AdvanceTime(49s);
  EXPECT_FALSE(harness_.IsBreakActive());
  EXPECT_EQ(Controller().GetStatusText(), "Running");
  harness_.AdvanceTime(5s);
  EXPECT_EQ(harness_.GetStats().notifications_shown, 1) << "the usual warning";
  harness_.AdvanceTime(8s);
  EXPECT_TRUE(harness_.IsBreakActive());

  harness_.AdvanceTime(6s);
  EXPECT_EQ(Controller().GetShortBreakCount(), 1);
}

/// Changing the headset or joining the next meeting frees the microphone for a moment.
TEST_F(CallIntegrationTest, AShortGapDoesNotEndTheCall)
{
  harness_.SetInCall(true);
  harness_.AdvanceTime(130s);
  harness_.SetInCall(false);
  harness_.AdvanceTime(20s);
  harness_.SetInCall(true);
  harness_.AdvanceTime(100s);

  EXPECT_FALSE(harness_.IsBreakActive());
  EXPECT_EQ(Controller().GetStatusText(), "Short break after the call");
}

TEST_F(CallIntegrationTest, ASnoozedBreakWaitsToo)
{
  AppConfig config = harness_.GetConfig();
  config.overlay.snooze_duration = Duration(30);
  harness_.UpdateConfig(config);
  harness_.AdvanceTime(121s);
  harness_.SimulateSnooze();
  ASSERT_EQ(harness_.GetCurrentState(), State::kSnoozed);

  harness_.SetInCall(true);
  harness_.AdvanceTime(60s);
  EXPECT_EQ(harness_.GetCurrentState(), State::kSnoozed);
  EXPECT_EQ(Controller().GetStatusText(), "Short break after the call");

  harness_.SetInCall(false);
  harness_.AdvanceTime(62s);
  EXPECT_TRUE(harness_.IsBreakActive());
}

TEST_F(CallIntegrationTest, BreakNowWorksDuringACall)
{
  harness_.SetInCall(true);
  harness_.AdvanceTime(130s);
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Break now"));
  harness_.AdvanceTime(1s);
  EXPECT_TRUE(harness_.IsBreakActive());

  harness_.AdvanceTime(6s);
  EXPECT_FALSE(harness_.IsBreakActive());
  EXPECT_EQ(Controller().GetStatusText(), "Running") << "nothing is held back any more";
}

TEST_F(CallIntegrationTest, AHeldBreakCanBeSkippedInTheTray)
{
  harness_.SetInCall(true);
  harness_.AdvanceTime(130s);
  ASSERT_TRUE(harness_.GetTrayIcon().ClickMenuItem("Skip next break"));
  harness_.AdvanceTime(1s);

  EXPECT_EQ(Controller().GetShortSkippedCount(), 1);
  EXPECT_EQ(Controller().GetStatusText(), "Running");
  harness_.SetInCall(false);
  harness_.AdvanceTime(70s);
  EXPECT_FALSE(harness_.IsBreakActive());
}

TEST_F(CallIntegrationTest, TurningTheSettingOffEndsTheWait)
{
  harness_.SetInCall(true);
  harness_.AdvanceTime(130s);
  AppConfig config = harness_.GetConfig();
  config.notification.hold_during_calls = false;
  harness_.UpdateConfig(config);

  harness_.AdvanceTime(62s);
  EXPECT_TRUE(harness_.IsBreakActive());
}

TEST_F(CallIntegrationTest, DoNotDisturbStillCountsAfterTheCall)
{
  harness_.SetInCall(true);
  harness_.AdvanceTime(130s);
  harness_.SetDndActive(true);
  harness_.SetInCall(false);
  harness_.AdvanceTime(62s);

  EXPECT_FALSE(harness_.IsBreakActive());
  EXPECT_EQ(harness_.GetStats().dnd_suppressions, 1);
}

/// Without this, an hour of listening counts as an hour away, and as the break.
TEST_F(CallIntegrationTest, TheIdleDetectorKnowsThatTheUserIsThere)
{
  EXPECT_FALSE(harness_.GetIdleDetector().IsUserPresent());
  harness_.SetInCall(true);
  harness_.AdvanceTime(1s);
  EXPECT_TRUE(harness_.GetIdleDetector().IsUserPresent());
  harness_.SetInCall(false);
  harness_.AdvanceTime(1s);
  EXPECT_FALSE(harness_.GetIdleDetector().IsUserPresent());
}

TEST_F(CallIntegrationTest, ALockDuringTheCallTakesTheHeldBreak)
{
  harness_.SetInCall(true);
  harness_.AdvanceTime(130s);
  for (int second = 1; second <= 7; ++second)
  {
    harness_.SimulateLock(std::chrono::seconds(second));
    harness_.AdvanceTime(1s);
  }
  harness_.SimulateActivity();
  harness_.SetInCall(false);
  harness_.AdvanceTime(62s);

  EXPECT_EQ(Controller().GetShortBreakCount(), 1);
  EXPECT_FALSE(harness_.IsBreakActive()) << "it was taken while the PC was locked";
}

/// @test A recorder that keeps the microphone open all day must not stop the breaks all day.
TEST_F(CallIntegrationTest, AnIgnoredAppHoldsNoBreaksBack)
{
  harness_.SetDeviceApps({{.id = "obs64.exe", .in_use = true}});
  harness_.AdvanceTime(130s);
  ASSERT_EQ(Controller().GetStatusText(), "Short break after the call");

  AppConfig config = harness_.GetConfig();
  config.notification.calls_ignored_apps = {"obs64.exe"};
  ASSERT_TRUE(Controller().UpdateConfig(config).empty());
  harness_.AdvanceTime(1s);
  EXPECT_EQ(Controller().GetStatusText(), "Running");
  harness_.AdvanceTime(61s);
  EXPECT_TRUE(harness_.IsBreakActive()) << "it comes after the same minute";

  harness_.AdvanceTime(10s);
  harness_.SetDeviceApps({{.id = "obs64.exe", .in_use = true}, {.id = "zoom.exe", .in_use = true}});
  harness_.AdvanceTime(130s);
  EXPECT_EQ(Controller().GetStatusText(), "Short break after the call") << "a real call counts";
}

}  // namespace blinkbreak::testing
