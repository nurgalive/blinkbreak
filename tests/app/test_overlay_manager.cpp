// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_overlay_manager.cpp
/// @brief Tests for OverlayManager on Slint's testing backend.

#include <slint.h>

#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "mock_platform.hpp"
#include "overlay.h"
#include "slint_test_backend.hpp"
#include "ui/overlay_manager.hpp"
#include "ui/ui_thread.hpp"

namespace blinkbreak::testing
{
namespace
{

std::string ToStdString(const slint::SharedString& value)
{
  return std::string(value.data(), value.size());
}

BreakInfo MakeBreak()
{
  BreakInfo info;
  info.type = BreakType::kLong;
  info.message = "Take a walk";
  info.duration = Duration(300);
  info.can_skip = true;
  info.can_snooze = true;
  info.snooze_duration = Duration(120);
  return info;
}

class OverlayManagerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    InitSlintTestBackend();
    monitors_ = std::make_shared<MockMonitorManager>();
    overlay_ = std::make_unique<OverlayManager>();
    overlay_->SetMonitorManager(monitors_);
  }

  void TearDown() override
  {
    PumpSlintEvents();
    overlay_.reset();
    EXPECT_EQ(PendingUiTaskCount(), 0);
  }

  std::shared_ptr<MockMonitorManager> monitors_;
  std::unique_ptr<OverlayManager> overlay_;
};

TEST_F(OverlayManagerTest, ShowCoversEveryMonitorWithTheBreakDetails)
{
  monitors_->SetDualMonitors();

  overlay_->Show(MakeBreak());
  EXPECT_FALSE(overlay_->IsVisible()) << "Show() runs on the event loop";
  PumpSlintEvents();

  ASSERT_TRUE(overlay_->IsVisible());
  const auto windows = overlay_->GetWindows();
  ASSERT_EQ(windows.size(), 2u);
  for (const auto& window : windows)
  {
    EXPECT_TRUE(window->window().is_visible());
    EXPECT_EQ(ToStdString(window->get_message()), "Take a walk");
    EXPECT_EQ(ToStdString(window->get_break_type()), "Long");
    EXPECT_EQ(ToStdString(window->get_time_remaining()), "05:00");
    EXPECT_EQ(ToStdString(window->get_snooze_label()), "Snooze (2 min)");
    EXPECT_TRUE(window->get_can_skip());
    EXPECT_TRUE(window->get_can_snooze());
  }
}

TEST_F(OverlayManagerTest, WindowsTakeTheirMonitorsSizeInPhysicalPixels)
{
  std::vector<platform::MonitorInfo> monitors(2);
  monitors[0] = {.id = 0,
                 .name = "Landscape",
                 .x = 0,
                 .y = 0,
                 .width = 2560,
                 .height = 1440,
                 .is_primary = true};
  monitors[1] = {.id = 1, .name = "Portrait", .x = 2560, .y = 0, .width = 1080, .height = 1920};
  monitors_->SetMonitors(monitors);

  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  const auto windows = overlay_->GetWindows();
  ASSERT_EQ(windows.size(), 2u);
  EXPECT_EQ(windows[0]->window().size().width, 2560u);
  EXPECT_EQ(windows[0]->window().size().height, 1440u);
  EXPECT_EQ(windows[1]->window().size().width, 1080u);
  EXPECT_EQ(windows[1]->window().size().height, 1920u);
}

TEST_F(OverlayManagerTest, PrimaryOnlyShowsOneWindow)
{
  monitors_->SetDualMonitors();
  overlay_->SetShowOnAllMonitors(false);

  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  EXPECT_EQ(overlay_->GetWindows().size(), 1u);
}

TEST_F(OverlayManagerTest, NoMonitorsFallsBackToOneWindow)
{
  monitors_->SetMonitors({});

  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  EXPECT_EQ(overlay_->GetWindows().size(), 1u);
  EXPECT_TRUE(overlay_->IsVisible());
}

TEST_F(OverlayManagerTest, HideClosesEveryWindow)
{
  monitors_->SetDualMonitors();
  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  overlay_->Hide();
  PumpSlintEvents();

  EXPECT_FALSE(overlay_->IsVisible());
  EXPECT_TRUE(overlay_->GetWindows().empty());
}

TEST_F(OverlayManagerTest, UpdatesReachTheShownWindows)
{
  monitors_->SetDualMonitors();
  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  overlay_->UpdateTimeRemaining("04:59", 0.25f);
  overlay_->UpdateMessage("Stretch");
  overlay_->UpdateActions(false, false);
  overlay_->UpdateOpacity(1.5f);
  PumpSlintEvents();

  for (const auto& window : overlay_->GetWindows())
  {
    EXPECT_EQ(ToStdString(window->get_time_remaining()), "04:59");
    EXPECT_FLOAT_EQ(window->get_progress(), 0.25f);
    EXPECT_EQ(ToStdString(window->get_message()), "Stretch");
    EXPECT_FALSE(window->get_can_skip());
    EXPECT_FALSE(window->get_can_snooze());
    EXPECT_FLOAT_EQ(window->get_overlay_opacity(), 1.0f) << "opacity is clamped";
  }
}

TEST_F(OverlayManagerTest, OpacitySetBeforeShowIsApplied)
{
  overlay_->UpdateOpacity(0.4f);
  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  const auto windows = overlay_->GetWindows();
  ASSERT_FALSE(windows.empty());
  EXPECT_FLOAT_EQ(windows.front()->get_overlay_opacity(), 0.4f);
}

TEST_F(OverlayManagerTest, ButtonsCallTheCallbacks)
{
  int skips = 0;
  int snoozes = 0;
  overlay_->SetOnSkip([&] { ++skips; });
  overlay_->SetOnSnooze([&] { ++snoozes; });
  monitors_->SetDualMonitors();
  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  const auto windows = overlay_->GetWindows();
  ASSERT_EQ(windows.size(), 2u);
  windows[0]->invoke_skip_clicked();
  windows[1]->invoke_snooze_clicked();

  EXPECT_EQ(skips, 1);
  EXPECT_EQ(snoozes, 1);
}

TEST_F(OverlayManagerTest, ClosingAWindowNeitherHidesNorSkipsTheBreak)
{
  int skips = 0;
  int closes = 0;
  overlay_->SetOnSkip([&] { ++skips; });
  overlay_->SetOnClosePreview([&] { ++closes; });
  monitors_->SetDualMonitors();
  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  const auto windows = overlay_->GetWindows();
  ASSERT_EQ(windows.size(), 2u);
  windows[0]->window().dispatch_close_requested_event();  // Alt+F4
  PumpSlintEvents();

  EXPECT_TRUE(windows[0]->window().is_visible());
  EXPECT_TRUE(overlay_->IsVisible());
  EXPECT_EQ(skips, 0);
  EXPECT_EQ(closes, 0);
}

TEST_F(OverlayManagerTest, EveryButtonAndClosingTheWindowClosesAPreview)
{
  int skips = 0;
  int snoozes = 0;
  int closes = 0;
  overlay_->SetOnSkip([&] { ++skips; });
  overlay_->SetOnSnooze([&] { ++snoozes; });
  overlay_->SetOnClosePreview([&] { ++closes; });
  overlay_->ShowPreview(MakeBreak());
  PumpSlintEvents();

  const auto windows = overlay_->GetWindows();
  ASSERT_EQ(windows.size(), 1u);
  EXPECT_TRUE(windows[0]->get_preview());
  windows[0]->invoke_skip_clicked();
  windows[0]->invoke_snooze_clicked();
  windows[0]->invoke_close_preview_clicked();
  windows[0]->window().dispatch_close_requested_event();

  EXPECT_EQ(closes, 4);
  EXPECT_EQ(skips, 0);
  EXPECT_EQ(snoozes, 0);
}

TEST_F(OverlayManagerTest, BreakThatReplacesAPreviewIsNoPreviewAndKeepsTheOpacity)
{
  overlay_->UpdateOpacity(0.4f);
  overlay_->ShowPreview(MakeBreak());
  PumpSlintEvents();
  overlay_->UpdateTimeRemaining("00:05", 0.5f);

  overlay_->UpdateOpacity(0.4f);
  overlay_->Show(MakeBreak());
  PumpSlintEvents();

  const auto windows = overlay_->GetWindows();
  ASSERT_EQ(windows.size(), 1u);
  EXPECT_FALSE(windows[0]->get_preview());
  EXPECT_FLOAT_EQ(windows[0]->get_overlay_opacity(), 0.4f);
  EXPECT_FLOAT_EQ(windows[0]->get_progress(), 0.0f);
}

TEST_F(OverlayManagerTest, DestroyingAShownOverlayPostsNothing)
{
  overlay_->Show(MakeBreak());
  PumpSlintEvents();
  ASSERT_TRUE(overlay_->IsVisible());

  overlay_.reset();

  // A posted Hide() would run on the destroyed manager.
  EXPECT_EQ(PendingUiTaskCount(), 0);
}

}  // namespace
}  // namespace blinkbreak::testing
