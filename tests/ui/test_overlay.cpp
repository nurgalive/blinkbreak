// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_overlay.cpp
/// @brief UI tests for BreakOverlay Slint component.

#include <gtest/gtest.h>

#include "overlay.h"
#include "ui_test_utils.hpp"

namespace blinkbreak::ui_test
{
namespace
{
using ui_test_overlay::BreakOverlay;

/// @test Verifies overlay properties round-trip.
/// @details Sets message, time, break type, and action toggles; expects getters to match.
TEST(OverlayUiTest, PropertiesRoundTrip)
{
  auto overlay = BreakOverlay::create();

  overlay->set_message("Hydrate");
  overlay->set_time_remaining("00:45");
  overlay->set_break_type("Long");
  overlay->set_can_skip(false);
  overlay->set_can_snooze(true);
  overlay->set_snooze_label("Snooze (7 min)");
  overlay->set_overlay_opacity(0.55f);

  EXPECT_EQ(ToStdString(overlay->get_message()), "Hydrate");
  EXPECT_EQ(ToStdString(overlay->get_time_remaining()), "00:45");
  EXPECT_EQ(ToStdString(overlay->get_break_type()), "Long");
  EXPECT_FALSE(overlay->get_can_skip());
  EXPECT_TRUE(overlay->get_can_snooze());
  EXPECT_EQ(ToStdString(overlay->get_snooze_label()), "Snooze (7 min)");
  EXPECT_FLOAT_EQ(overlay->get_overlay_opacity(), 0.55f);
}

/// @test Verifies skip and snooze callbacks invoke.
/// @details Ensures both callbacks fire once when invoked.
TEST(OverlayUiTest, SkipAndSnoozeCallbacksInvoke)
{
  auto overlay = BreakOverlay::create();

  CallbackSpy skip_spy;
  CallbackSpy snooze_spy;

  overlay->on_skip_clicked([&skip_spy]() { skip_spy(); });
  overlay->on_snooze_clicked([&snooze_spy]() { snooze_spy(); });

  overlay->invoke_skip_clicked();
  overlay->invoke_snooze_clicked();

  EXPECT_EQ(skip_spy.count, 1);
  EXPECT_EQ(snooze_spy.count, 1);
}

constexpr const char* kTabKey = "\t";
constexpr const char* kReturnKey = "\n";
constexpr const char* kSpaceKey = " ";

/// Presses and releases a key in the overlay window.
void PressKey(const slint::ComponentHandle<BreakOverlay>& overlay, const char* key)
{
  overlay->window().dispatch_key_press_event(key);
  overlay->window().dispatch_key_release_event(key);
}

/// Counts the overlay's skip and snooze callbacks.
struct ActionSpies
{
  explicit ActionSpies(const slint::ComponentHandle<BreakOverlay>& overlay)
  {
    overlay->on_skip_clicked([this]() { skip(); });
    overlay->on_snooze_clicked([this]() { snooze(); });
  }

  CallbackSpy skip;
  CallbackSpy snooze;
};

/// @test Tab reaches Skip, and Enter presses it.
TEST(OverlayUiTest, TabThenEnterPressesSkip)
{
  auto overlay = BreakOverlay::create();
  ActionSpies spies(overlay);

  PressKey(overlay, kTabKey);
  PressKey(overlay, kReturnKey);

  EXPECT_EQ(spies.skip.count, 1);
  EXPECT_EQ(spies.snooze.count, 0);
}

/// @test A second Tab reaches Snooze, and Space presses it.
TEST(OverlayUiTest, SecondTabThenSpacePressesSnooze)
{
  auto overlay = BreakOverlay::create();
  ActionSpies spies(overlay);

  PressKey(overlay, kTabKey);
  PressKey(overlay, kTabKey);
  PressKey(overlay, kSpaceKey);

  EXPECT_EQ(spies.skip.count, 0);
  EXPECT_EQ(spies.snooze.count, 1);
}

/// @test Tab skips a hidden Skip button and goes to Snooze.
TEST(OverlayUiTest, TabGoesToSnoozeWhenSkipIsNotAllowed)
{
  auto overlay = BreakOverlay::create();
  overlay->set_can_skip(false);
  ActionSpies spies(overlay);

  PressKey(overlay, kTabKey);
  PressKey(overlay, kReturnKey);

  EXPECT_EQ(spies.skip.count, 0);
  EXPECT_EQ(spies.snooze.count, 1);
}

/// @test Enter and Space before any Tab press nothing, so typing when a break starts does not
/// skip or snooze it.
TEST(OverlayUiTest, KeysPressNothingUntilTabFocusesAButton)
{
  auto overlay = BreakOverlay::create();
  ActionSpies spies(overlay);

  PressKey(overlay, kReturnKey);
  PressKey(overlay, kSpaceKey);
  PressKey(overlay, "s");

  EXPECT_EQ(spies.skip.count, 0);
  EXPECT_EQ(spies.snooze.count, 0);
}

/// @test Verifies overlay remains independent from app theme properties.
TEST(OverlayUiTest, OverlayPropertiesRemainUnchangedByThemeWork)
{
  auto overlay = BreakOverlay::create();

  EXPECT_EQ(ToStdString(overlay->get_message()), "Take a break!");
  EXPECT_EQ(ToStdString(overlay->get_time_remaining()), "00:20");
  EXPECT_EQ(ToStdString(overlay->get_break_type()), "Short");
  EXPECT_TRUE(overlay->get_can_skip());
  EXPECT_TRUE(overlay->get_can_snooze());
}

/// @test The bar is as full as the break is over, and never longer than its track.
TEST(OverlayUiTest, ProgressBarFillsWithTheBreak)
{
  auto overlay = BreakOverlay::create();
  overlay->window().set_size(slint::LogicalSize({1920, 1080}));
  const float track = overlay->get_progress_bar_width();
  EXPECT_GT(track, 100.0F);
  EXPECT_FLOAT_EQ(overlay->get_progress_fill_width(), 0.0F);

  overlay->set_progress(0.25F);
  EXPECT_FLOAT_EQ(overlay->get_progress_fill_width(), track / 4);

  overlay->set_progress(1.5F);
  EXPECT_FLOAT_EQ(overlay->get_progress_fill_width(), track);
}

/// @test A preview can be closed even when a break would have no buttons.
TEST(OverlayUiTest, PreviewHasACloseButton)
{
  auto overlay = BreakOverlay::create();
  overlay->set_can_skip(false);
  overlay->set_can_snooze(false);
  ActionSpies spies(overlay);
  CallbackSpy close_spy;
  overlay->on_close_preview_clicked([&close_spy]() { close_spy(); });

  PressKey(overlay, kTabKey);
  PressKey(overlay, kReturnKey);
  EXPECT_EQ(close_spy.count, 0) << "a break has no such button";

  overlay->set_preview(true);
  PressKey(overlay, kTabKey);
  PressKey(overlay, kReturnKey);
  EXPECT_EQ(close_spy.count, 1);
  EXPECT_EQ(spies.skip.count, 0);
  EXPECT_EQ(spies.snooze.count, 0);
}

/// @test A message that is wider than the screen goes on in the next line.
TEST(OverlayUiTest, LongMessageWraps)
{
  auto overlay = BreakOverlay::create();
  overlay->window().set_size(slint::LogicalSize({1080, 1920}));
  overlay->set_message("Look out of the window");
  const float one_line = overlay->get_message_height();

  overlay->set_message(
      "Look out of the window for a while, find the furthest thing you can see, and follow its "
      "outline slowly with your eyes until the break is over");

  EXPECT_GT(overlay->get_message_height(), 1.5F * one_line);
}

}  // namespace
}  // namespace blinkbreak::ui_test
