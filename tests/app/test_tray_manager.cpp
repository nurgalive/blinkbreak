// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_tray_manager.cpp
/// @brief Tests for TrayManager with a mock tray icon.

#include <memory>
#include <string>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "mock_platform.hpp"
#include "ui/tray_manager.hpp"

namespace blinkbreak::testing
{
namespace
{

using ::testing::Contains;
using ::testing::ElementsAre;
using ::testing::Not;

class TrayManagerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    auto icon = std::make_unique<MockTrayIcon>();
    icon_ = icon.get();
    TrayManager::Callbacks callbacks{
        .on_show_window = [this] { ++show_window_calls_; },
        .on_break_now = [this] { ++break_now_calls_; },
        .on_skip_next_break = [this] { ++skip_next_break_calls_; },
        .on_start_pause = [this] { ++start_pause_calls_; },
        .on_timed_pause = [this](TimedPause length) { timed_pauses_.push_back(length); },
        .on_settings = [this] { ++settings_calls_; },
        .on_quit = [this] { ++quit_calls_; },
    };
    tray_ = std::make_unique<TrayManager>(std::move(callbacks), std::move(icon));
  }

  MockTrayIcon* icon_ = nullptr;
  std::unique_ptr<TrayManager> tray_;
  int show_window_calls_ = 0;
  int break_now_calls_ = 0;
  int skip_next_break_calls_ = 0;
  int start_pause_calls_ = 0;
  std::vector<TimedPause> timed_pauses_;
  int settings_calls_ = 0;
  int quit_calls_ = 0;
};

TEST_F(TrayManagerTest, UsesTheSuppliedIconAndBuildsTheMenu)
{
  EXPECT_TRUE(tray_->IsEnabled());
  EXPECT_THAT(icon_->GetMenuTexts(),
              ElementsAre("Show BlinkBreak", "Not started", "Break now", "Skip next break", "Start",
                          "Pause for 30 minutes", "Pause for 1 hour",
                          "Pause until tomorrow (06:00)", "Settings...", "Quit"));
  EXPECT_EQ(icon_->GetTooltip(), "BlinkBreak - Not started");
  EXPECT_EQ(icon_->GetIconId(), 0);
}

TEST_F(TrayManagerTest, ShowAndHideDriveTheIcon)
{
  EXPECT_TRUE(tray_->Show());
  EXPECT_TRUE(icon_->IsVisible());
  tray_->Hide();
  EXPECT_FALSE(icon_->IsVisible());
}

TEST_F(TrayManagerTest, ShowReportsAFailedIcon)
{
  icon_->SetShowSucceeds(false);
  EXPECT_FALSE(tray_->Show());
}

TEST_F(TrayManagerTest, MenuItemsCallTheirCallbacks)
{
  tray_->Update({.state = State::kPaused, .can_break_now = true});
  EXPECT_TRUE(icon_->ClickMenuItem("Show BlinkBreak"));
  EXPECT_TRUE(icon_->ClickMenuItem("Start"));
  EXPECT_TRUE(icon_->ClickMenuItem("Break now"));
  EXPECT_TRUE(icon_->ClickMenuItem("Skip next break"));
  EXPECT_TRUE(icon_->ClickMenuItem("Pause for 30 minutes"));
  EXPECT_TRUE(icon_->ClickMenuItem("Pause for 1 hour"));
  EXPECT_TRUE(icon_->ClickMenuItem("Pause until tomorrow (06:00)"));
  EXPECT_TRUE(icon_->ClickMenuItem("Settings..."));
  EXPECT_TRUE(icon_->ClickMenuItem("Quit"));

  EXPECT_EQ(show_window_calls_, 1);
  EXPECT_EQ(start_pause_calls_, 1);
  EXPECT_EQ(break_now_calls_, 1);
  EXPECT_EQ(skip_next_break_calls_, 1);
  EXPECT_THAT(timed_pauses_, ElementsAre(TimedPause::kThirtyMinutes, TimedPause::kOneHour,
                                         TimedPause::kUntilTomorrow));
  EXPECT_EQ(settings_calls_, 1);
  EXPECT_EQ(quit_calls_, 1);
}

TEST_F(TrayManagerTest, DoubleClickShowsTheWindow)
{
  icon_->SimulateDoubleClick();
  EXPECT_EQ(show_window_calls_, 1);
}

TEST_F(TrayManagerTest, RunningStatusShowsTheCountdownAndPauseItem)
{
  tray_->Update({.state = State::kRunning,
                 .time_until_break = Duration(125),
                 .next_break = BreakType::kLong,
                 .text = "Running",
                 .can_break_now = true});

  EXPECT_EQ(icon_->GetTooltip(), "BlinkBreak - Long break in 02:05");
  EXPECT_EQ(icon_->GetIconId(), 1);
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Pause"));
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Break now"));
}

TEST_F(TrayManagerTest, MenuShowsTheTimeUntilTheNextBreakInWholeMinutes)
{
  const auto line_for = [this](Duration left)
  {
    tray_->Update({.state = State::kRunning, .time_until_break = left, .text = "Running"});
    return icon_->GetMenuTexts().at(1);
  };

  EXPECT_EQ(line_for(Duration(600)), "Short break in 10 min");
  EXPECT_EQ(line_for(Duration(432)), "Short break in 7 min");
  EXPECT_EQ(line_for(Duration(60)), "Short break in 1 min");
  EXPECT_EQ(line_for(Duration(59)), "Short break in less than a minute");
  EXPECT_EQ(line_for(Duration(3900)), "Short break in 1 h 5 min");
  EXPECT_FALSE(icon_->IsMenuItemEnabled("Short break in 1 h 5 min")) << "it is only information";

  tray_->Update({.state = State::kSnoozed,
                 .time_until_break = Duration(300),
                 .next_break = BreakType::kLong,
                 .text = "Snoozed"});
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Long break in 5 min"));
}

TEST_F(TrayManagerTest, MenuSaysWhyThereIsNoNextBreak)
{
  tray_->Update({.state = State::kPaused, .text = "Paused until 14:30"});
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Paused until 14:30"));

  tray_->Update({.state = State::kRunning, .text = "Breaks are off"});
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Breaks are off"));
}

TEST_F(TrayManagerTest, MenuOffersSkipOnlyWhenTheSettingsAllowIt)
{
  tray_->Update({.state = State::kRunning, .can_break_now = true, .allow_skip = false});
  EXPECT_THAT(icon_->GetMenuTexts(), Not(Contains("Skip next break")));
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Break now"));

  tray_->Update({.state = State::kRunning, .can_break_now = true, .allow_skip = true});
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Skip next break"));
}

TEST_F(TrayManagerTest, PausedStatusShowsItsTextAndStartItem)
{
  tray_->Update({.state = State::kRunning, .time_until_break = Duration(60), .text = "Running"});
  tray_->Update({.state = State::kPaused, .text = "Paused until 14:30"});

  EXPECT_EQ(icon_->GetTooltip(), "BlinkBreak - Paused until 14:30");
  EXPECT_EQ(icon_->GetIconId(), 0);
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Start"));
}

TEST_F(TrayManagerTest, TimedPausesNeedTimersThatWereStarted)
{
  EXPECT_FALSE(icon_->IsMenuItemEnabled("Pause for 1 hour"));
  tray_->Update({.state = State::kRunning});
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Pause for 1 hour"));
  // A pause that is already on can get an end, or another one.
  tray_->Update({.state = State::kPaused});
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Pause for 1 hour"));
}

TEST_F(TrayManagerTest, BreakDisablesTheItemsThatWouldDoNothing)
{
  tray_->Update({.state = State::kBreakActive, .text = "Break active"});

  EXPECT_FALSE(icon_->IsMenuItemEnabled("Break now"));
  EXPECT_FALSE(icon_->IsMenuItemEnabled("Skip next break"));
  EXPECT_FALSE(icon_->IsMenuItemEnabled("Pause"));
  EXPECT_FALSE(icon_->IsMenuItemEnabled("Pause for 1 hour"));
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Quit"));
  EXPECT_EQ(icon_->GetIconId(), 1);
}

TEST_F(TrayManagerTest, MenuShowsWhenTomorrowStarts)
{
  tray_->Update({.state = State::kRunning, .tomorrow_starts_at = "04:30"});

  EXPECT_TRUE(icon_->IsMenuItemEnabled("Pause until tomorrow (04:30)"));
}

}  // namespace
}  // namespace blinkbreak::testing
