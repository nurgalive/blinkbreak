// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_break_scheduler.cpp
/// @brief Unit tests for the BreakScheduler class.

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "core/break_scheduler.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;

/// @brief Test fixture for BreakScheduler tests.
class BreakSchedulerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    short_config_.enabled = true;
    short_config_.interval = 10s;
    short_config_.duration = 2s;
    short_config_.messages = {"Short break!"};
    short_config_.rotate_messages = true;

    long_config_.enabled = true;
    long_config_.interval = 60s;
    long_config_.duration = 5s;
    long_config_.messages = {"Long break!"};
    long_config_.rotate_messages = true;

    overlay_config_.allow_skip = true;
    overlay_config_.allow_snooze = true;
    overlay_config_.snooze_duration = 5s;

    scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);
  }

  BreakConfig short_config_;
  BreakConfig long_config_;
  OverlayConfig overlay_config_;
  std::unique_ptr<BreakScheduler> scheduler_;
};

// ============================================================================
// Initial State Tests
// ============================================================================

/// @test Scheduler starts in not running state.
TEST_F(BreakSchedulerTest, StartsNotRunning)
{
  EXPECT_FALSE(scheduler_->IsRunning());
  EXPECT_FALSE(scheduler_->IsBreakActive());
}

/// @test Start sets running state.
TEST_F(BreakSchedulerTest, StartSetsRunning)
{
  scheduler_->Start();
  EXPECT_TRUE(scheduler_->IsRunning());
}

// ============================================================================
// Timer Tests
// ============================================================================

/// @test GetTimeUntilNextBreak returns correct time.
TEST_F(BreakSchedulerTest, GetTimeUntilNextBreakReturnsCorrectTime)
{
  scheduler_->Start();
  auto time = scheduler_->GetTimeUntilNextBreak();

  ASSERT_TRUE(time.has_value());
  EXPECT_EQ(*time, 10s);  // Short break interval
}

/// @test Timer counts down on Update.
TEST_F(BreakSchedulerTest, TimerCountsDownOnUpdate)
{
  scheduler_->Start();
  scheduler_->Update(5s);

  auto time = scheduler_->GetTimeUntilNextBreak();
  ASSERT_TRUE(time.has_value());
  EXPECT_EQ(*time, 5s);
}

/// @test Break triggers when timer expires.
TEST_F(BreakSchedulerTest, BreakTriggersWhenTimerExpires)
{
  bool break_started = false;
  scheduler_->SetOnBreakStart([&break_started](const BreakInfo&) { break_started = true; });

  scheduler_->Start();
  scheduler_->Update(10s);

  EXPECT_TRUE(break_started);
  EXPECT_TRUE(scheduler_->IsBreakActive());
}

/// @test Break remaining time is available while active.
/// @details Ensures GetTimeUntilBreakEnds reports the active break countdown.
TEST_F(BreakSchedulerTest, BreakRemainingTimeAvailableDuringActiveBreak)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger short break

  auto remaining = scheduler_->GetTimeUntilBreakEnds();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 2s);

  scheduler_->Update(1s);
  remaining = scheduler_->GetTimeUntilBreakEnds();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 1s);
}

// ============================================================================
// Break Type Tests
// ============================================================================

/// @test GetNextBreakType returns short break first.
TEST_F(BreakSchedulerTest, GetNextBreakTypeReturnsShortFirst)
{
  scheduler_->Start();
  EXPECT_EQ(scheduler_->GetNextBreakType(), BreakType::kShort);
}

/// @test When timers align, long break should be selected.
TEST_F(BreakSchedulerTest, GetNextBreakTypePrefersLongOnTie)
{
  short_config_.interval = 10s;
  long_config_.interval = 10s;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);

  scheduler_->Start();
  EXPECT_EQ(scheduler_->GetNextBreakType(), BreakType::kLong);
}

/// @test When timers expire together, long break should trigger.
TEST_F(BreakSchedulerTest, LongBreakTriggersWhenTimersAlign)
{
  short_config_.interval = 10s;
  long_config_.interval = 10s;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);

  BreakType triggered_type = BreakType::kShort;
  scheduler_->SetOnBreakStart([&triggered_type](const BreakInfo& info)
                              { triggered_type = info.type; });

  scheduler_->Start();
  scheduler_->Update(10s);

  EXPECT_EQ(triggered_type, BreakType::kLong);
  EXPECT_TRUE(scheduler_->IsBreakActive());
}

/// @test Long break triggers at correct interval.
TEST_F(BreakSchedulerTest, LongBreakTriggersAtCorrectInterval)
{
  short_config_.enabled = false;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);

  BreakType triggered_type = BreakType::kShort;
  scheduler_->SetOnBreakStart([&triggered_type](const BreakInfo& info)
                              { triggered_type = info.type; });

  scheduler_->Start();
  scheduler_->Update(60s);

  EXPECT_EQ(triggered_type, BreakType::kLong);
}

/// @test Short break completion does not reset long timer progress.
TEST_F(BreakSchedulerTest, ShortBreakDoesNotResetLongTimer)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger short break

  EXPECT_TRUE(scheduler_->IsBreakActive());

  scheduler_->Update(2s);  // Complete short break duration

  auto long_time = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(long_time.has_value());
  EXPECT_EQ(*long_time, 50s);
}

/// @test Long break triggers even with periodic short breaks.
TEST_F(BreakSchedulerTest, LongBreakTriggersWithShortBreaksActive)
{
  long_config_.interval = 25s;
  long_config_.duration = 5s;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);

  BreakType triggered_type = BreakType::kShort;
  scheduler_->SetOnBreakStart([&triggered_type](const BreakInfo& info)
                              { triggered_type = info.type; });

  scheduler_->Start();

  scheduler_->Update(10s);  // Short break at t=10
  scheduler_->Update(2s);   // Complete short break

  scheduler_->Update(10s);  // Short break at t=20
  scheduler_->Update(2s);   // Complete short break

  scheduler_->Update(5s);  // Long break at t=25

  EXPECT_EQ(triggered_type, BreakType::kLong);
  EXPECT_TRUE(scheduler_->IsBreakActive());
}

// ============================================================================
// Pause/Resume Tests
// ============================================================================

/// @test Pause stops timer.
TEST_F(BreakSchedulerTest, PauseStopsTimer)
{
  scheduler_->Start();
  scheduler_->Update(5s);
  scheduler_->Pause();
  scheduler_->Update(5s);

  EXPECT_FALSE(scheduler_->IsRunning());
  auto time = scheduler_->GetTimeUntilNextBreak();
  EXPECT_FALSE(time.has_value());
}

/// @test Resume continues timer.
TEST_F(BreakSchedulerTest, ResumeContinuesTimer)
{
  scheduler_->Start();
  scheduler_->Update(5s);
  scheduler_->Pause();
  scheduler_->Resume();

  EXPECT_TRUE(scheduler_->IsRunning());
  auto time = scheduler_->GetTimeUntilNextBreak();
  EXPECT_EQ(*time, 5s);
}

// ============================================================================
// Skip/Snooze Tests
// ============================================================================

/// @test SkipBreak ends active break.
TEST_F(BreakSchedulerTest, SkipBreakEndsActiveBreak)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger break

  EXPECT_TRUE(scheduler_->IsBreakActive());
  scheduler_->SkipBreak();
  EXPECT_FALSE(scheduler_->IsBreakActive());
}

/// @test SnoozeBreak delays break.
TEST_F(BreakSchedulerTest, SnoozeBreakDelaysBreak)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger break

  scheduler_->SnoozeBreak();
  EXPECT_FALSE(scheduler_->IsBreakActive());
}

/// @test Snooze extends both short and long timers.
TEST_F(BreakSchedulerTest, SnoozeExtendsTimers)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger short break

  scheduler_->SnoozeBreak(5s);

  auto short_remaining = scheduler_->GetTimeUntilShortBreak();
  auto long_remaining = scheduler_->GetTimeUntilLongBreak();

  ASSERT_TRUE(short_remaining.has_value());
  ASSERT_TRUE(long_remaining.has_value());
  EXPECT_EQ(*short_remaining, 5s);
  EXPECT_EQ(*long_remaining, 55s);
}

/// @test Snooze updates interval totals for progress calculations.
TEST_F(BreakSchedulerTest, SnoozeUpdatesIntervalTotals)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger short break

  scheduler_->SnoozeBreak(5s);

  EXPECT_EQ(scheduler_->GetShortIntervalTotal(), 15s);
  EXPECT_EQ(scheduler_->GetLongIntervalTotal(), 65s);
}

// ============================================================================
// Callback Tests
// ============================================================================

/// @test BreakInfo contains correct data.
TEST_F(BreakSchedulerTest, BreakInfoContainsCorrectData)
{
  BreakInfo received_info{};
  scheduler_->SetOnBreakStart([&received_info](const BreakInfo& info) { received_info = info; });

  scheduler_->Start();
  scheduler_->Update(10s);

  EXPECT_EQ(received_info.type, BreakType::kShort);
  EXPECT_EQ(received_info.duration, 2s);
  EXPECT_EQ(received_info.message, "Short break!");
  EXPECT_TRUE(received_info.can_skip);
  EXPECT_TRUE(received_info.can_snooze);
}

/// @test Warning callback fires at correct time.
TEST_F(BreakSchedulerTest, WarningCallbackFiresAtCorrectTime)
{
  bool warning_received = false;
  scheduler_->SetOnWarning([&warning_received](BreakType, Duration) { warning_received = true; },
                           3s);

  scheduler_->Start();
  scheduler_->Update(7s);  // 3s remaining

  EXPECT_TRUE(warning_received);
}

// ============================================================================
// Reset Tests
// ============================================================================

/// @test Reset stops scheduler and resets timers.
TEST_F(BreakSchedulerTest, ResetStopsAndResetsTimers)
{
  scheduler_->Start();
  scheduler_->Update(5s);
  scheduler_->Reset();

  EXPECT_FALSE(scheduler_->IsRunning());
  EXPECT_FALSE(scheduler_->IsBreakActive());
}

// ============================================================================
// Configuration Update Tests
// ============================================================================

/// @test UpdateConfig changes messages.
TEST_F(BreakSchedulerTest, UpdateConfigChangesMessages)
{
  short_config_.messages = {"New message!"};
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  BreakInfo received_info{};
  scheduler_->SetOnBreakStart([&received_info](const BreakInfo& info) { received_info = info; });

  scheduler_->Start();
  scheduler_->Update(10s);

  EXPECT_EQ(received_info.message, "New message!");
}

/// @test UpdateConfig keeps the message rotation when the messages do not change, so saving an
/// unrelated setting does not show the first message again.
TEST_F(BreakSchedulerTest, UpdateConfigKeepsMessageRotationWhenMessagesUnchanged)
{
  short_config_.messages = {"First", "Second", "Third"};
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  std::vector<std::string> shown;
  scheduler_->SetOnBreakStart([&shown](const BreakInfo& info) { shown.push_back(info.message); });
  scheduler_->Start();
  scheduler_->Update(10s);  // First break starts.
  scheduler_->Update(2s);   // and ends.

  overlay_config_.allow_skip = false;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);
  scheduler_->Update(10s);

  ASSERT_EQ(shown.size(), 2u);
  EXPECT_EQ(shown[0], "First");
  EXPECT_EQ(shown[1], "Second");
}

/// @test UpdateConfig does NOT reset timers when only messages change.
TEST_F(BreakSchedulerTest, UpdateConfigPreservesTimersWhenOnlyMessagesChange)
{
  scheduler_->Start();
  scheduler_->Update(4s);  // 6s remain on short timer

  // Change only the messages — intervals unchanged.
  short_config_.messages = {"Different message"};
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  // Scheduler should still be running with elapsed progress preserved.
  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 6s);
}

/// @test UpdateConfig does NOT reset timers when only overlay settings change.
TEST_F(BreakSchedulerTest, UpdateConfigPreservesTimersWhenOverlaySettingsChange)
{
  scheduler_->Start();
  scheduler_->Update(3s);  // 7s remain on short timer

  // Change overlay opacity and all-monitors flag — no interval changes.
  overlay_config_.opacity = 1.0f;
  overlay_config_.show_on_all_monitors = false;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 7s);
}

/// @test UpdateConfig does NOT reset timers when only the snooze duration changes.
TEST_F(BreakSchedulerTest, UpdateConfigPreservesTimersWhenSnoozeDurationChanges)
{
  scheduler_->Start();
  scheduler_->Update(6s);  // 4s remain on short timer

  // Change only snooze duration.
  overlay_config_.snooze_duration = 10s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 4s);
}

/// @test UpdateConfig does NOT reset timers when only enabled flags change.
TEST_F(BreakSchedulerTest, UpdateConfigPreservesTimersWhenEnabledFlagChanges)
{
  // Disable long break only — intervals unchanged.
  short_config_.enabled = true;
  long_config_.enabled = false;

  scheduler_->Start();
  scheduler_->Update(5s);  // 5s remain on short timer

  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 5s);
}

/// @test Enabling a break starts its timer when running.
TEST_F(BreakSchedulerTest, UpdateConfigStartsLongTimerWhenEnabled)
{
  long_config_.enabled = false;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);

  scheduler_->Start();
  scheduler_->Update(5s);  // 5s remain on short timer

  long_config_.enabled = true;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsRunning());
  auto short_remaining = scheduler_->GetTimeUntilShortBreak();
  auto long_remaining = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(short_remaining.has_value());
  ASSERT_TRUE(long_remaining.has_value());
  EXPECT_EQ(*short_remaining, 5s);
  EXPECT_EQ(*long_remaining, 60s);
}

/// @test UpdateConfig RESETS timers when the short break interval changes.
TEST_F(BreakSchedulerTest, UpdateConfigResetsTimersWhenShortIntervalChanges)
{
  scheduler_->Start();
  scheduler_->Update(4s);  // 6s would remain on old 10s timer

  // Change short interval to 20s.
  short_config_.interval = 20s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  // Timer should be reset to new interval (20s), running from scratch.
  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 20s);
}

/// @test UpdateConfig RESETS timers when the long break interval changes.
TEST_F(BreakSchedulerTest, UpdateConfigResetsTimersWhenLongIntervalChanges)
{
  scheduler_->Start();
  scheduler_->Update(5s);  // 55s would remain on old 60s long timer

  // Change long interval to 30s.
  long_config_.interval = 30s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 30s);
}

/// @test When interval changes, the running state is preserved after reset.
TEST_F(BreakSchedulerTest, UpdateConfigPreservesRunningStateWhenIntervalChanges)
{
  // Verify: was running → still running after reset.
  scheduler_->Start();
  EXPECT_TRUE(scheduler_->IsRunning());

  short_config_.interval = 15s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsRunning());

  // Verify: was NOT running → still not running after reset.
  scheduler_->Reset();
  EXPECT_FALSE(scheduler_->IsRunning());

  short_config_.interval = 20s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_FALSE(scheduler_->IsRunning());
}

/// @test UpdateConfig applies new break duration without resetting interval timers.
TEST_F(BreakSchedulerTest, UpdateConfigAppliesNewBreakDurationWithoutResettingTimers)
{
  scheduler_->Start();
  scheduler_->Update(5s);  // 5s remain on short timer

  // Change only the break duration (how long the break itself lasts).
  short_config_.duration = 10s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  // Interval timer progress must be intact.
  EXPECT_TRUE(scheduler_->IsRunning());
  auto remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(remaining.has_value());
  EXPECT_EQ(*remaining, 5s);

  // Trigger the break and verify the new duration is used.
  BreakInfo received_info{};
  scheduler_->SetOnBreakStart([&received_info](const BreakInfo& info) { received_info = info; });
  scheduler_->Update(5s);  // Expire the short timer

  EXPECT_EQ(received_info.duration, 10s);
}

/// @test SuppressBreak ends the active break without calling OnBreakEnd.
TEST_F(BreakSchedulerTest, SuppressBreakEndsBreakWithoutCallback)
{
  bool callback_called = false;
  scheduler_->SetOnBreakEnd([&callback_called](const BreakInfo&) { callback_called = true; });

  scheduler_->Start();
  scheduler_->Update(10s);  // Expire the short timer to trigger a break
  ASSERT_TRUE(scheduler_->IsBreakActive());

  scheduler_->SuppressBreak();

  EXPECT_FALSE(callback_called);
  EXPECT_FALSE(scheduler_->IsBreakActive());
  EXPECT_TRUE(scheduler_->IsRunning());

  auto short_remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(short_remaining.has_value());
  EXPECT_EQ(*short_remaining, short_config_.interval);
}

/// @test SuppressBreak leaves the timers alone when no break is active.
TEST_F(BreakSchedulerTest, SuppressBreakDoesNothingWhenNotInBreak)
{
  scheduler_->Start();
  scheduler_->Update(5s);

  scheduler_->SuppressBreak();

  EXPECT_TRUE(scheduler_->IsRunning());
  EXPECT_FALSE(scheduler_->IsBreakActive());
  auto short_remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(short_remaining.has_value());
  EXPECT_EQ(*short_remaining, 5s);
  auto long_remaining = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(long_remaining.has_value());
  EXPECT_EQ(*long_remaining, 55s);
}

/// @test A suppressed short break keeps the long timer's progress, like a skipped one.
TEST_F(BreakSchedulerTest, SuppressedShortBreakKeepsLongTimerProgress)
{
  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger short break
  ASSERT_TRUE(scheduler_->IsBreakActive());

  scheduler_->SuppressBreak();

  auto long_remaining = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(long_remaining.has_value());
  EXPECT_EQ(*long_remaining, 50s);
  EXPECT_EQ(scheduler_->GetLongIntervalTotal(), long_config_.interval);
}

/// @test A suppressed long break resets the long timer.
TEST_F(BreakSchedulerTest, SuppressedLongBreakResetsLongTimer)
{
  short_config_.enabled = false;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);

  scheduler_->Start();
  scheduler_->Update(60s);  // Trigger long break
  ASSERT_TRUE(scheduler_->IsBreakActive());

  scheduler_->SuppressBreak();

  auto long_remaining = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(long_remaining.has_value());
  EXPECT_EQ(*long_remaining, long_config_.interval);
}

/// @test The long break still comes when every short break before it is suppressed.
TEST_F(BreakSchedulerTest, LongBreakTriggersWhenShortBreaksAreSuppressed)
{
  int short_breaks = 0;
  int long_breaks = 0;
  scheduler_->SetOnBreakStart(
      [&](const BreakInfo& info)
      {
        if (info.type == BreakType::kShort)
        {
          ++short_breaks;
          scheduler_->SuppressBreak();  // As AppController does during DND
        }
        else
        {
          ++long_breaks;
        }
      });

  scheduler_->Start();
  for (int second = 0; second < 60; ++second)
  {
    scheduler_->Update(1s);
  }

  EXPECT_EQ(short_breaks, 5);  // At 10, 20, 30, 40 and 50 s
  EXPECT_EQ(long_breaks, 1);   // At 60 s
  EXPECT_TRUE(scheduler_->IsBreakActive());
}

/// @test Changing an interval during a break keeps the break running until it ends.
TEST_F(BreakSchedulerTest, IntervalChangeDuringBreakKeepsBreakActive)
{
  int break_ends = 0;
  scheduler_->SetOnBreakEnd([&break_ends](const BreakInfo&) { ++break_ends; });

  scheduler_->Start();
  scheduler_->Update(10s);  // Trigger short break (2 s)
  ASSERT_TRUE(scheduler_->IsBreakActive());

  short_config_.interval = 20s;
  long_config_.interval = 90s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);

  EXPECT_TRUE(scheduler_->IsBreakActive());
  EXPECT_TRUE(scheduler_->IsRunning());
  auto break_remaining = scheduler_->GetTimeUntilBreakEnds();
  ASSERT_TRUE(break_remaining.has_value());
  EXPECT_EQ(*break_remaining, 2s);

  scheduler_->Update(2s);  // The break ends and starts the new interval timers

  EXPECT_EQ(break_ends, 1);
  EXPECT_FALSE(scheduler_->IsBreakActive());
  auto short_remaining = scheduler_->GetTimeUntilShortBreak();
  ASSERT_TRUE(short_remaining.has_value());
  EXPECT_EQ(*short_remaining, 20s);
  auto long_remaining = scheduler_->GetTimeUntilLongBreak();
  ASSERT_TRUE(long_remaining.has_value());
  EXPECT_EQ(*long_remaining, 90s);
}

// ============================================================================
// Break Now Tests
// ============================================================================

/// @test A break asked for starts at once and reaches the break start callback.
TEST_F(BreakSchedulerTest, StartBreakNowStartsTheBreakAtOnce)
{
  std::vector<BreakInfo> started;
  scheduler_->SetOnBreakStart([&started](const BreakInfo& info) { started.push_back(info); });
  scheduler_->Start();
  scheduler_->Update(3s);

  EXPECT_TRUE(scheduler_->StartBreakNow(BreakType::kShort));

  EXPECT_TRUE(scheduler_->IsBreakActive());
  ASSERT_EQ(started.size(), 1U);
  EXPECT_EQ(started[0].type, BreakType::kShort);
  EXPECT_EQ(started[0].duration, 2s);
}

/// @test No break starts while the scheduler is stopped, paused or already in a break.
TEST_F(BreakSchedulerTest, StartBreakNowNeedsARunningSchedulerWithoutABreak)
{
  int starts = 0;
  scheduler_->SetOnBreakStart([&starts](const BreakInfo&) { ++starts; });

  EXPECT_FALSE(scheduler_->StartBreakNow(BreakType::kShort));

  scheduler_->Start();
  scheduler_->Pause();
  EXPECT_FALSE(scheduler_->StartBreakNow(BreakType::kShort));

  scheduler_->Resume();
  EXPECT_TRUE(scheduler_->StartBreakNow(BreakType::kShort));
  EXPECT_FALSE(scheduler_->StartBreakNow(BreakType::kLong));
  EXPECT_EQ(starts, 1);
}

/// @test A break type that is off cannot be started on request.
TEST_F(BreakSchedulerTest, StartBreakNowRefusesABreakTypeThatIsOff)
{
  long_config_.enabled = false;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);
  scheduler_->Start();

  EXPECT_FALSE(scheduler_->StartBreakNow(BreakType::kLong));
  EXPECT_FALSE(scheduler_->IsBreakActive());
}

/// @test After a short break taken early, the short interval starts over and the long one goes on.
TEST_F(BreakSchedulerTest, ShortBreakTakenEarlyRestartsOnlyTheShortInterval)
{
  scheduler_->Start();
  scheduler_->Update(4s);

  ASSERT_TRUE(scheduler_->StartBreakNow(BreakType::kShort));
  scheduler_->Update(2s);  // The break ends.

  EXPECT_FALSE(scheduler_->IsBreakActive());
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(10s));
  EXPECT_EQ(scheduler_->GetTimeUntilLongBreak(), std::optional<Duration>(56s));
}

/// @test After a long break taken early, both intervals start over.
TEST_F(BreakSchedulerTest, LongBreakTakenEarlyRestartsBothIntervals)
{
  scheduler_->Start();
  scheduler_->Update(4s);

  ASSERT_TRUE(scheduler_->StartBreakNow(BreakType::kLong));
  scheduler_->Update(5s);  // The break ends.

  EXPECT_FALSE(scheduler_->IsBreakActive());
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(10s));
  EXPECT_EQ(scheduler_->GetTimeUntilLongBreak(), std::optional<Duration>(60s));
}

/// @test The time left on the intervals is known while the timers are paused.
TEST_F(BreakSchedulerTest, IntervalRemainingIsKnownWhilePaused)
{
  scheduler_->Start();
  const auto total = scheduler_->GetShortIntervalTotal();
  scheduler_->Update(1000ms);
  scheduler_->Pause();

  EXPECT_FALSE(scheduler_->GetTimeUntilShortBreak().has_value());
  EXPECT_EQ(scheduler_->GetShortIntervalRemaining(), total - Duration(1));
}

/// @test Without any break type there is no next break.
TEST_F(BreakSchedulerTest, NoNextBreakWhileBothBreakTypesAreOff)
{
  short_config_.enabled = false;
  long_config_.enabled = false;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);
  scheduler_->Start();

  EXPECT_FALSE(scheduler_->GetTimeUntilNextBreak().has_value());
  EXPECT_FALSE(scheduler_->SkipNextBreak().has_value());
}

/// @test A changed break length applies to the next break, not to the active one.
TEST_F(BreakSchedulerTest, ActiveBreakKeepsItsLengthWhenTheConfigChanges)
{
  scheduler_->Start();
  scheduler_->Update(10s);
  ASSERT_EQ(scheduler_->GetTimeUntilBreakEnds(), std::optional<Duration>(2s));

  short_config_.duration = 9s;
  scheduler_->UpdateConfig(short_config_, long_config_, overlay_config_);
  scheduler_->Update(1s);

  EXPECT_EQ(scheduler_->GetTimeUntilBreakEnds(), std::optional<Duration>(1s));
}

// ============================================================================
// Skip Next Break Tests
// ============================================================================

/// @test A skipped short break moves on by one interval, and the long one stays where it is.
TEST_F(BreakSchedulerTest, SkipNextBreakMovesTheShortBreakByOneInterval)
{
  int starts = 0;
  int ends = 0;
  scheduler_->SetOnBreakStart([&starts](const BreakInfo&) { ++starts; });
  scheduler_->SetOnBreakEnd([&ends](const BreakInfo&) { ++ends; });
  scheduler_->Start();
  scheduler_->Update(4s);

  EXPECT_EQ(scheduler_->SkipNextBreak(), std::optional<BreakType>(BreakType::kShort));

  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(16s));
  EXPECT_EQ(scheduler_->GetTimeUntilLongBreak(), std::optional<Duration>(56s));
  EXPECT_EQ(scheduler_->GetShortIntervalTotal(), 20s) << "for the progress ring";
  EXPECT_EQ(scheduler_->GetLongIntervalTotal(), 60s);

  scheduler_->Update(15s);
  EXPECT_EQ(starts, 0);
  scheduler_->Update(1s);
  EXPECT_EQ(starts, 1);
  EXPECT_EQ(ends, 0);

  // The break after that comes at the normal time again.
  scheduler_->Update(2s);
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(10s));
  EXPECT_EQ(scheduler_->GetShortIntervalTotal(), 10s);
}

/// @test Skipping twice skips two breaks.
TEST_F(BreakSchedulerTest, SkipNextBreakTwiceSkipsTwoBreaks)
{
  scheduler_->Start();
  scheduler_->Update(4s);

  scheduler_->SkipNextBreak();
  scheduler_->SkipNextBreak();

  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(26s));
}

/// @test A short break that is due with or right after a skipped long break does not replace it.
TEST_F(BreakSchedulerTest, SkippedLongBreakIsNotReplacedByAShortOne)
{
  // Short breaks are due 3 s after the long one.
  short_config_.interval = 63s;
  scheduler_ = std::make_unique<BreakScheduler>(short_config_, long_config_, overlay_config_);
  scheduler_->Start();
  scheduler_->Update(50s);

  EXPECT_EQ(scheduler_->SkipNextBreak(), std::optional<BreakType>(BreakType::kLong));

  // As if both intervals had started over when the long break was due, in 10 s.
  EXPECT_EQ(scheduler_->GetTimeUntilLongBreak(), std::optional<Duration>(70s));
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(73s));
}

/// @test The next break is announced again after a skip.
TEST_F(BreakSchedulerTest, SkipNextBreakAllowsANewWarning)
{
  int warnings = 0;
  scheduler_->SetOnWarning([&warnings](BreakType, Duration) { ++warnings; }, 3s);
  scheduler_->Start();
  scheduler_->Update(8s);
  ASSERT_EQ(warnings, 1);

  scheduler_->SkipNextBreak();
  scheduler_->Update(1s);
  EXPECT_EQ(warnings, 1);
  scheduler_->Update(8s);
  EXPECT_EQ(warnings, 2);
}

/// @test There is no next break to skip during a break and while the timers stand still.
TEST_F(BreakSchedulerTest, SkipNextBreakNeedsRunningTimers)
{
  EXPECT_FALSE(scheduler_->SkipNextBreak().has_value());

  scheduler_->Start();
  scheduler_->Pause();
  EXPECT_FALSE(scheduler_->SkipNextBreak().has_value());

  scheduler_->Resume();
  scheduler_->Update(10s);
  ASSERT_TRUE(scheduler_->IsBreakActive());
  EXPECT_FALSE(scheduler_->SkipNextBreak().has_value());
  EXPECT_TRUE(scheduler_->IsBreakActive());
}

// ============================================================================
// Postpone Next Break Tests
// ============================================================================

/// @test Both breaks move back by the same time, so their order stays.
TEST_F(BreakSchedulerTest, PostponeNextBreakMovesBothBreaks)
{
  int starts = 0;
  scheduler_->SetOnBreakStart([&starts](const BreakInfo&) { ++starts; });
  scheduler_->Start();
  scheduler_->Update(4s);

  EXPECT_EQ(scheduler_->PostponeNextBreak(5s), std::optional<BreakType>(BreakType::kShort));

  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(11s));
  EXPECT_EQ(scheduler_->GetTimeUntilLongBreak(), std::optional<Duration>(61s));
  EXPECT_EQ(scheduler_->GetShortIntervalTotal(), 15s);
  EXPECT_EQ(scheduler_->GetLongIntervalTotal(), 65s);

  scheduler_->Update(10s);
  EXPECT_EQ(starts, 0);
  scheduler_->Update(1s);
  EXPECT_EQ(starts, 1);
}

/// @test The warning that was already sent comes again before the new time.
TEST_F(BreakSchedulerTest, PostponeNextBreakAllowsANewWarning)
{
  int warnings = 0;
  scheduler_->SetOnWarning([&warnings](BreakType, Duration) { ++warnings; }, 3s);
  scheduler_->Start();
  scheduler_->Update(8s);
  ASSERT_EQ(warnings, 1);

  scheduler_->PostponeNextBreak(5s);
  scheduler_->Update(1s);
  EXPECT_EQ(warnings, 1);
  scheduler_->Update(3s);
  EXPECT_EQ(warnings, 2);
}

/// @test A break that waits for the end of a call can be postponed too.
TEST_F(BreakSchedulerTest, PostponeNextBreakStartsTheTimerOfAHeldBreakAgain)
{
  scheduler_->Start();
  scheduler_->HoldBreaks();
  scheduler_->Update(10s);
  ASSERT_EQ(scheduler_->GetHeldBreak(), std::optional<BreakType>(BreakType::kShort));

  scheduler_->PostponeNextBreak(5s);
  EXPECT_FALSE(scheduler_->GetHeldBreak().has_value());
  scheduler_->Update(2s);
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(3s));
}

/// @test There is nothing to postpone during a break, while the timers stand still, or by no time.
TEST_F(BreakSchedulerTest, PostponeNextBreakNeedsRunningTimersAndATime)
{
  EXPECT_FALSE(scheduler_->PostponeNextBreak(5s).has_value());

  scheduler_->Start();
  EXPECT_FALSE(scheduler_->PostponeNextBreak(0s).has_value());
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), std::optional<Duration>(10s));

  scheduler_->Update(10s);
  ASSERT_TRUE(scheduler_->IsBreakActive());
  EXPECT_FALSE(scheduler_->PostponeNextBreak(5s).has_value());
}

// ============================================================================
// Holding Breaks Back
// ============================================================================

/// @test A due break waits, and comes after the delay once breaks are released.
TEST_F(BreakSchedulerTest, HeldBreakComesAfterTheDelay)
{
  scheduler_->Start();
  scheduler_->HoldBreaks();
  scheduler_->Update(9s);
  EXPECT_FALSE(scheduler_->GetHeldBreak());

  scheduler_->Update(1s);
  scheduler_->Update(20s);
  EXPECT_FALSE(scheduler_->IsBreakActive());
  EXPECT_EQ(scheduler_->GetHeldBreak(), BreakType::kShort);

  scheduler_->ReleaseBreaks(6s);
  EXPECT_FALSE(scheduler_->GetHeldBreak());
  EXPECT_EQ(scheduler_->GetTimeUntilNextBreak(), 6s);
  scheduler_->Update(5s);
  EXPECT_FALSE(scheduler_->IsBreakActive());
  scheduler_->Update(1s);
  EXPECT_TRUE(scheduler_->IsBreakActive());

  scheduler_->Update(2s);
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), 10s) << "a full interval after the break";
}

/// @test The long timer runs on, so a long call ends with one long break, not with two breaks.
TEST_F(BreakSchedulerTest, OnlyTheLongBreakComesWhenBothWereHeldBack)
{
  std::vector<BreakType> started;
  scheduler_->SetOnBreakStart([&started](const BreakInfo& info) { started.push_back(info.type); });
  scheduler_->Start();
  scheduler_->HoldBreaks();
  for (int second = 0; second < 90; ++second)
  {
    scheduler_->Update(1s);
  }
  EXPECT_EQ(scheduler_->GetHeldBreak(), BreakType::kLong);

  scheduler_->ReleaseBreaks(6s);
  for (int second = 0; second < 6 + 5 + 9; ++second)
  {
    scheduler_->Update(1s);
  }
  EXPECT_EQ(started, std::vector<BreakType>{BreakType::kLong});
}

/// @test A break due right after a call waits for the delay too; a later one keeps its time.
TEST_F(BreakSchedulerTest, ReleaseOnlyDelaysABreakThatIsDueSooner)
{
  scheduler_->Start();
  scheduler_->HoldBreaks();
  scheduler_->Update(8s);
  scheduler_->ReleaseBreaks(6s);
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), 6s);
  EXPECT_EQ(scheduler_->GetTimeUntilLongBreak(), 52s);

  scheduler_->ReleaseBreaks(30s);
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), 6s) << "nothing was held back";
}

/// @test No warning for a break that will not come, but one before it does.
TEST_F(BreakSchedulerTest, WarningComesAfterTheRelease)
{
  int warnings = 0;
  scheduler_->SetOnWarning([&warnings](BreakType, Duration) { ++warnings; }, 3s);
  scheduler_->Start();
  scheduler_->HoldBreaks();
  for (int second = 0; second < 15; ++second)
  {
    scheduler_->Update(1s);
  }
  EXPECT_EQ(warnings, 0);

  scheduler_->ReleaseBreaks(6s);
  scheduler_->Update(2s);
  EXPECT_EQ(warnings, 0);
  scheduler_->Update(1s);
  EXPECT_EQ(warnings, 1);
}

/// @test Pausing and resuming while a break is held back neither starts nor loses it.
TEST_F(BreakSchedulerTest, HeldBreakSurvivesAPause)
{
  scheduler_->Start();
  scheduler_->HoldBreaks();
  scheduler_->Update(10s);

  scheduler_->Pause();
  scheduler_->Resume();
  scheduler_->Update(5s);
  EXPECT_FALSE(scheduler_->IsBreakActive());
  EXPECT_EQ(scheduler_->GetHeldBreak(), BreakType::kShort);

  scheduler_->Pause();
  scheduler_->ReleaseBreaks(6s);
  scheduler_->Update(20s);
  EXPECT_FALSE(scheduler_->IsBreakActive()) << "paused";
  scheduler_->Resume();
  scheduler_->Update(6s);
  EXPECT_TRUE(scheduler_->IsBreakActive());
}

/// @test Skipping the held break starts the next interval.
TEST_F(BreakSchedulerTest, HeldBreakCanBeSkipped)
{
  scheduler_->Start();
  scheduler_->HoldBreaks();
  scheduler_->Update(10s);

  EXPECT_EQ(scheduler_->SkipNextBreak(), BreakType::kShort);
  EXPECT_FALSE(scheduler_->GetHeldBreak());
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), 10s);

  scheduler_->Update(4s);
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), 6s) << "the timer runs again";
}

/// @test A break the user asks for starts although breaks are held back.
TEST_F(BreakSchedulerTest, RequestedBreakIsNotHeldBack)
{
  scheduler_->Start();
  scheduler_->HoldBreaks();
  scheduler_->Update(10s);

  EXPECT_TRUE(scheduler_->StartBreakNow(BreakType::kShort));
  EXPECT_TRUE(scheduler_->IsBreakActive());
  scheduler_->Update(2s);
  EXPECT_FALSE(scheduler_->GetHeldBreak()) << "it was that break";
  EXPECT_EQ(scheduler_->GetTimeUntilShortBreak(), 10s);
}

}  // namespace
}  // namespace blinkbreak
