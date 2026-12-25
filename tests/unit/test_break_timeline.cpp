// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_break_timeline.cpp
/// @brief Unit tests for the timeline of the Timer tab.

#include <chrono>
#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "core/break_timeline.hpp"

namespace blinkbreak
{
namespace
{
using namespace std::chrono_literals;

constexpr std::chrono::system_clock::time_point kNow{1'000'000'000s};

/// Short breaks of 30 s every 30 minutes and a long one every 2 hours, 4 minutes in.
TimelineInput HalfHourInput()
{
  return {.now = kNow,
          .short_left = 26min,
          .long_left = 116min,
          .short_interval = 30min,
          .short_duration = 30s,
          .elapsed = 4min};
}

/// @test A cycle has its short breaks and ends with the long one, in equal stretches.
TEST(BreakTimelineTest, CycleEndsWithTheLongBreak)
{
  const BreakTimeline timeline = BuildBreakTimeline(HalfHourInput());

  ASSERT_EQ(timeline.steps.size(), 4U);
  EXPECT_EQ(timeline.hidden_breaks, 0);
  EXPECT_EQ(timeline.steps[0].state, TimelineStepState::kNext);
  EXPECT_NEAR(timeline.steps[0].fill, 4.0 / 30.0, 0.001);
  for (std::size_t i = 0; i < 4; ++i)
  {
    const TimelineStep& step = timeline.steps[i];
    EXPECT_EQ(step.type, i == 3 ? BreakType::kLong : BreakType::kShort);
    EXPECT_NEAR(step.start, 0.25 * static_cast<double>(i), 0.001);
    EXPECT_NEAR(step.end, 0.25 * static_cast<double>(i + 1), 0.001);
    if (i > 0)
    {
      EXPECT_EQ(step.state, TimelineStepState::kLater);
      EXPECT_EQ(step.fill, 0);
    }
  }
}

/// @test The timers stand still during a break, so each one moves the times after it.
TEST(BreakTimelineTest, TimesCountTheBreaksInBetween)
{
  const BreakTimeline timeline = BuildBreakTimeline(HalfHourInput());

  ASSERT_EQ(timeline.steps.size(), 4U);
  EXPECT_EQ(timeline.steps[0].at, kNow + 26min);
  EXPECT_EQ(timeline.steps[1].at, kNow + 56min + 30s);
  EXPECT_EQ(timeline.steps[2].at, kNow + 86min + 60s);
  EXPECT_EQ(timeline.steps[3].at, kNow + 116min + 90s);
}

/// @test Breaks that are over stay on the timeline, with the time they were taken.
TEST(BreakTimelineTest, PastBreaksStay)
{
  TimelineInput input = HalfHourInput();
  input.elapsed = 75min;
  input.short_left = 15min;
  input.long_left = 45min;
  input.past = {{.at = kNow - 46min, .elapsed = 30min, .taken = true},
                {.at = kNow - 15min, .elapsed = 60min, .taken = false}};

  const BreakTimeline timeline = BuildBreakTimeline(input);

  ASSERT_EQ(timeline.steps.size(), 4U);
  EXPECT_EQ(timeline.steps[0].state, TimelineStepState::kTaken);
  EXPECT_EQ(timeline.steps[0].at, kNow - 46min);
  EXPECT_EQ(timeline.steps[0].fill, 1);
  EXPECT_EQ(timeline.steps[1].state, TimelineStepState::kSkipped);
  EXPECT_EQ(timeline.steps[2].state, TimelineStepState::kNext);
  EXPECT_NEAR(timeline.steps[2].fill, 0.5, 0.001);
  EXPECT_NEAR(timeline.steps[2].start, 0.5, 0.001);
  EXPECT_EQ(timeline.steps[3].type, BreakType::kLong);
}

/// @test At the same moment, the long break comes and the short one does not.
TEST(BreakTimelineTest, LongBreakReplacesAShortOneAtTheSameTime)
{
  TimelineInput input = HalfHourInput();
  input.short_left = 10min;
  input.long_left = 10min;
  input.elapsed = 110min;

  const BreakTimeline timeline = BuildBreakTimeline(input);

  ASSERT_EQ(timeline.steps.size(), 1U);
  EXPECT_EQ(timeline.steps[0].type, BreakType::kLong);
  EXPECT_EQ(timeline.steps[0].state, TimelineStepState::kNext);
  EXPECT_EQ(timeline.steps[0].end, 1);
}

/// @test A short stretch still has room for its time, and the others share the rest.
TEST(BreakTimelineTest, NoStretchIsTooSmallForItsTime)
{
  TimelineInput input = HalfHourInput();
  input.short_left = 1min;
  input.long_left = 32min;  // The last stretch stands for one minute.
  input.elapsed = 88min;
  input.past = {{.at = kNow - 88min, .elapsed = 10s, .taken = true}};

  const BreakTimeline timeline = BuildBreakTimeline(input);

  ASSERT_EQ(timeline.steps.size(), 4U);
  double end = 0;
  for (const TimelineStep& step : timeline.steps)
  {
    EXPECT_EQ(step.start, end);
    EXPECT_GE(step.end - step.start, 1.0 / kMaxTimelineSteps - 0.002);
    end = step.end;
  }
  EXPECT_EQ(end, 1);
  EXPECT_GT(timeline.steps[1].end - timeline.steps[1].start,
            timeline.steps[2].end - timeline.steps[2].start);
}

/// @test Of too many breaks, the past ones go first.
TEST(BreakTimelineTest, PastBreaksGiveWay)
{
  TimelineInput input = HalfHourInput();
  input.short_interval = 10min;
  input.elapsed = 65min;
  input.short_left = 5min;
  input.long_left = 95min;  // Nine short breaks and the long one.
  for (int i = 1; i <= 6; ++i)
  {
    input.past.push_back({.at = kNow, .elapsed = i * 10min, .taken = true});
  }

  const BreakTimeline timeline = BuildBreakTimeline(input);

  ASSERT_EQ(timeline.steps.size(), static_cast<std::size_t>(kMaxTimelineSteps));
  EXPECT_EQ(timeline.hidden_breaks, 0);
  EXPECT_EQ(timeline.steps[1].state, TimelineStepState::kTaken);
  EXPECT_EQ(timeline.steps[2].state, TimelineStepState::kNext);
}

/// @test If the breaks ahead are too many, it says how many are missing before the long one.
TEST(BreakTimelineTest, TooManyShortBreaksAreCounted)
{
  TimelineInput input = HalfHourInput();
  input.short_interval = 1min;
  input.short_left = 1min;
  input.long_left = 480min;
  input.elapsed = Duration::zero();

  const BreakTimeline timeline = BuildBreakTimeline(input);

  ASSERT_LT(timeline.steps.size(), static_cast<std::size_t>(kMaxTimelineSteps));
  const auto shown_short_breaks = static_cast<int>(timeline.steps.size()) - 1;
  EXPECT_EQ(timeline.hidden_breaks + shown_short_breaks, 479);
  EXPECT_EQ(timeline.steps.back().type, BreakType::kLong);
  EXPECT_EQ(timeline.steps.back().at, kNow + 480min + 479 * 30s);
  EXPECT_GT(timeline.steps.back().end - timeline.steps.back().start, 0.25);
}

/// @test Without long breaks there is no cycle, only the next few short breaks.
TEST(BreakTimelineTest, WithoutLongBreaksTheNextShortOnesShow)
{
  TimelineInput input = HalfHourInput();
  input.long_left.reset();
  input.past = {{.at = kNow, .elapsed = 1min, .taken = true}};

  const BreakTimeline timeline = BuildBreakTimeline(input);

  ASSERT_EQ(timeline.steps.size(), static_cast<std::size_t>(kStepsWithoutLongBreaks));
  EXPECT_EQ(timeline.steps[0].state, TimelineStepState::kNext);
  EXPECT_EQ(timeline.steps[3].type, BreakType::kShort);
  EXPECT_EQ(timeline.steps[3].at, kNow + 116min + 90s);
}

/// @test Without short breaks one stretch leads to the long one, and without any breaks there is
/// no timeline.
TEST(BreakTimelineTest, WithoutShortBreaksOnlyTheLongOneShows)
{
  TimelineInput input = HalfHourInput();
  input.short_left.reset();
  const BreakTimeline timeline = BuildBreakTimeline(input);
  ASSERT_EQ(timeline.steps.size(), 1U);
  EXPECT_EQ(timeline.steps[0].at, kNow + 116min);
  EXPECT_NEAR(timeline.steps[0].fill, 4.0 / 120.0, 0.001);

  input.long_left.reset();
  EXPECT_TRUE(BuildBreakTimeline(input).steps.empty());
}

/// @test A time that only wobbles stays, and one that really changed does not.
TEST(BreakTimelineTest, SteadyTimesIgnoreAWobble)
{
  const BreakTimeline shown = BuildBreakTimeline(HalfHourInput());
  TimelineInput input = HalfHourInput();
  input.now += 1s;
  BreakTimeline next = BuildBreakTimeline(input);
  KeepSteadyTimes(shown, next);
  EXPECT_EQ(next.steps[0].at, shown.steps[0].at);

  input.now += 5min;
  next = BuildBreakTimeline(input);
  KeepSteadyTimes(shown, next);
  EXPECT_EQ(next.steps[0].at, kNow + 31min + 1s);
}

}  // namespace
}  // namespace blinkbreak
