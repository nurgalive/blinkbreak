// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_app_id.cpp
/// @brief Unit tests for the ids of apps that use the microphone and camera.

#include <gtest/gtest.h>

#include "blinkbreak/app_id.hpp"

namespace blinkbreak
{
namespace
{

TEST(AppIdTest, CaseMakesNoDifference)
{
  EXPECT_TRUE(IsSameApp("obs64.exe", "OBS64.EXE"));
  EXPECT_FALSE(IsSameApp("obs64.exe", "obs32.exe"));
  EXPECT_FALSE(IsSameApp("obs64.exe", "obs64"));
}

TEST(AppIdTest, TheLabelOfAStoreAppLeavesThePublisherOut)
{
  EXPECT_EQ(AppLabel("MSTeams_8wekyb3d8bbwe"), "MSTeams");
  EXPECT_EQ(AppLabel("Some_Recorder_8wekyb3d8bbwe"), "Some_Recorder");
}

TEST(AppIdTest, TheLabelOfADesktopAppIsItsFileName)
{
  EXPECT_EQ(AppLabel("obs64.exe"), "obs64.exe");
  EXPECT_EQ(AppLabel("my_recorder.exe"), "my_recorder.exe");
  EXPECT_EQ(AppLabel("x_abcdefghi.exe"), "x_abcdefghi.exe") << "as long as a publisher";
  EXPECT_EQ(AppLabel("_8wekyb3d8bbwe"), "_8wekyb3d8bbwe") << "nothing would be left";
  EXPECT_EQ(AppLabel(""), "");
}

}  // namespace
}  // namespace blinkbreak
