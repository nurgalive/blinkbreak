// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_timer_display.cpp
/// @brief UI tests for the Timer tab's progress ring (TimerRing).

#include <gtest/gtest.h>

#include "timer_display.h"
#include "ui_test_utils.hpp"

namespace blinkbreak::ui_test
{
namespace
{
using ui_test_timer_display::TimerDisplayWindow;

/// @test The ring starts empty, with a zero countdown and no caption.
TEST(TimerRingUiTest, DefaultValues)
{
  auto ring = TimerDisplayWindow::create();

  EXPECT_EQ(ToStdString(ring->get_time()), "00:00");
  EXPECT_EQ(ToStdString(ring->get_caption()), "");
  EXPECT_FLOAT_EQ(ring->get_progress(), 0.0f);
  EXPECT_TRUE(ring->get_running());
  EXPECT_FLOAT_EQ(ring->get_sweep(), 0.0f);
}

/// @test The filled part of the ring follows the progress, clockwise from the top.
TEST(TimerRingUiTest, SweepFollowsTheProgress)
{
  auto ring = TimerDisplayWindow::create();

  ring->set_progress(0.25f);
  EXPECT_FLOAT_EQ(ring->get_sweep(), 90.0f);

  ring->set_progress(1.0f);
  EXPECT_FLOAT_EQ(ring->get_sweep(), 360.0f);
}

/// @test Progress outside 0 to 1 neither empties the ring backwards nor wraps it around.
TEST(TimerRingUiTest, SweepStaysWithinOneTurn)
{
  auto ring = TimerDisplayWindow::create();

  ring->set_progress(-0.5f);
  EXPECT_FLOAT_EQ(ring->get_sweep(), 0.0f);

  ring->set_progress(1.5f);
  EXPECT_FLOAT_EQ(ring->get_sweep(), 360.0f);
}

/// @test The ring turns grey while the timers are not running.
TEST(TimerRingUiTest, RingIsGreyWhileNotRunning)
{
  auto ring = TimerDisplayWindow::create();
  const auto running_color = ring->get_fill_color();

  ring->set_running(false);

  EXPECT_NE(ring->get_fill_color(), running_color);
}

/// @test The countdown and its caption show as set.
TEST(TimerRingUiTest, ShowsTheCountdownAndCaption)
{
  auto ring = TimerDisplayWindow::create();

  ring->set_time("07:42");
  ring->set_caption("until the short break");

  EXPECT_EQ(ToStdString(ring->get_time()), "07:42");
  EXPECT_EQ(ToStdString(ring->get_caption()), "until the short break");
}

}  // namespace
}  // namespace blinkbreak::ui_test
