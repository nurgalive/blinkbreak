// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_timer_display.cpp
/// @brief UI tests for the Timer tab's timeline (CycleTimeline).

#include <memory>

#include <gtest/gtest.h>

#include "timer_display.h"
#include "ui_test_utils.hpp"

namespace blinkbreak::ui_test
{
namespace
{
using ui_test_timer_display::CycleStep;
using ui_test_timer_display::TimerDisplayWindow;

/// @test The timeline is gray while the timers are not running.
TEST(CycleTimelineUiTest, TimelineIsGrayWhileNotRunning)
{
  auto timeline = TimerDisplayWindow::create();
  const auto running_color = timeline->get_highlight();

  timeline->set_running(false);

  EXPECT_NE(timeline->get_highlight(), running_color);
}

/// @test The steps show as set, and the timeline takes them also when it is empty.
TEST(CycleTimelineUiTest, ShowsTheSteps)
{
  auto timeline = TimerDisplayWindow::create();
  auto steps = std::make_shared<slint::VectorModel<CycleStep>>();
  timeline->set_steps(steps);
  EXPECT_EQ(timeline->get_steps()->row_count(), 0U);

  CycleStep short_break{};
  short_break.time = "15:00";
  short_break.end = 0.5F;
  short_break.fill = 0.25F;
  short_break.next = true;
  CycleStep long_break{};
  long_break.time = "15:30";
  long_break.start = 0.5F;
  long_break.end = 1;
  long_break.is_long = true;
  steps->push_back(short_break);
  steps->push_back(long_break);
  timeline->set_clock("14:34");
  timeline->set_hidden_breaks(3);

  ASSERT_EQ(timeline->get_steps()->row_count(), 2U);
  EXPECT_EQ(ToStdString(timeline->get_steps()->row_data(1)->time), "15:30");
  EXPECT_EQ(ToStdString(timeline->get_clock()), "14:34");
  EXPECT_EQ(timeline->get_hidden_breaks(), 3);
}

}  // namespace
}  // namespace blinkbreak::ui_test
