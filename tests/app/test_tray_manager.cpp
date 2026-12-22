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

class TrayManagerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    auto icon = std::make_unique<MockTrayIcon>();
    icon_ = icon.get();
    TrayManager::Callbacks callbacks{
        .on_show_window = [this] { ++show_window_calls_; },
        .on_start_pause = [this] { ++start_pause_calls_; },
        .on_settings = [this] { ++settings_calls_; },
        .on_quit = [this] { ++quit_calls_; },
    };
    tray_ = std::make_unique<TrayManager>(std::move(callbacks), std::move(icon));
  }

  MockTrayIcon* icon_ = nullptr;
  std::unique_ptr<TrayManager> tray_;
  int show_window_calls_ = 0;
  int start_pause_calls_ = 0;
  int settings_calls_ = 0;
  int quit_calls_ = 0;
};

TEST_F(TrayManagerTest, UsesTheSuppliedIconAndBuildsTheMenu)
{
  EXPECT_TRUE(tray_->IsEnabled());
  EXPECT_THAT(icon_->GetMenuTexts(),
              ElementsAre("Show BlinkBreak", "Start", "Settings...", "Quit"));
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
  EXPECT_TRUE(icon_->ClickMenuItem("Show BlinkBreak"));
  EXPECT_TRUE(icon_->ClickMenuItem("Start"));
  EXPECT_TRUE(icon_->ClickMenuItem("Settings..."));
  EXPECT_TRUE(icon_->ClickMenuItem("Quit"));

  EXPECT_EQ(show_window_calls_, 1);
  EXPECT_EQ(start_pause_calls_, 1);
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
                 .text = "Running"});

  EXPECT_EQ(icon_->GetTooltip(), "BlinkBreak - Long break in 02:05");
  EXPECT_EQ(icon_->GetIconId(), 1);
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Pause"));
}

TEST_F(TrayManagerTest, PausedStatusShowsItsTextAndStartItem)
{
  tray_->Update({.state = State::kRunning, .time_until_break = Duration(60), .text = "Running"});
  tray_->Update({.state = State::kPaused, .text = "Paused"});

  EXPECT_EQ(icon_->GetTooltip(), "BlinkBreak - Paused");
  EXPECT_EQ(icon_->GetIconId(), 0);
  EXPECT_THAT(icon_->GetMenuTexts(), Contains("Start"));
}

TEST_F(TrayManagerTest, BreakDisablesTheItemsThatWouldDoNothing)
{
  tray_->Update({.state = State::kBreakActive, .text = "Break active"});

  EXPECT_FALSE(icon_->IsMenuItemEnabled("Pause"));
  EXPECT_TRUE(icon_->IsMenuItemEnabled("Quit"));
  EXPECT_EQ(icon_->GetIconId(), 1);
}

}  // namespace
}  // namespace blinkbreak::testing
