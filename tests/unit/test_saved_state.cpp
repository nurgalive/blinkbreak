// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_saved_state.cpp
/// @brief Unit tests for SavedState and state.json.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

#include <gtest/gtest.h>

#include "core/saved_state.hpp"
#include "temp_dir.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;

constexpr std::chrono::sys_seconds kNow{1'798'016'400s};

TEST(SavedStateTest, JsonKeepsThePause)
{
  const SavedState state{.pause_until = kNow + 16h};

  EXPECT_EQ(state.ToJson(), R"({"version":1,"pause_until":1798074000})");
  EXPECT_EQ(SavedState::FromJson(state.ToJson()), state);
}

TEST(SavedStateTest, JsonWithoutAPauseHasNoEnd)
{
  EXPECT_EQ(SavedState{}.ToJson(), R"({"version":1})");
  EXPECT_EQ(SavedState::FromJson(R"({"version":1})"), SavedState{});
  EXPECT_EQ(SavedState::FromJson(R"({"version":1,"pause_until":null})"), SavedState{});
}

TEST(SavedStateTest, JsonOfANewerVersionLoads)
{
  const auto state =
      SavedState::FromJson(R"({"version":2,"mood":"good","pause_until":1798016400})");

  ASSERT_TRUE(state);
  EXPECT_EQ(state->pause_until, kNow);
}

TEST(SavedStateTest, BrokenJsonIsAnError)
{
  EXPECT_FALSE(SavedState::FromJson(""));
  EXPECT_FALSE(SavedState::FromJson(R"({"version":1,"pause_until":17980)"));
  EXPECT_FALSE(SavedState::FromJson(R"({"version":1,"pause_until":"06:00"})"));
}

TEST(SavedStateTest, PauseThatIsNotOverContinues)
{
  EXPECT_EQ(PauseToContinue({.pause_until = kNow + 1s}, kNow), kNow + 1s);
  EXPECT_EQ(PauseToContinue({.pause_until = kNow + 16h}, kNow + 500ms), kNow + 16h);
  // Until tomorrow, on the day the clocks go back.
  EXPECT_EQ(PauseToContinue({.pause_until = kNow + 25h}, kNow), kNow + 25h);
}

TEST(SavedStateTest, PauseThatIsOverDoesNotContinue)
{
  EXPECT_EQ(PauseToContinue({}, kNow), std::nullopt);
  EXPECT_EQ(PauseToContinue({.pause_until = kNow}, kNow), std::nullopt);
  EXPECT_EQ(PauseToContinue({.pause_until = kNow - 1h}, kNow), std::nullopt);
}

/// @test A wrong clock or a damaged file does not turn the breaks off for years.
TEST(SavedStateTest, PauseLongerThanTheAppOffersDoesNotContinue)
{
  using Limits = std::numeric_limits<std::chrono::seconds::rep>;
  EXPECT_EQ(PauseToContinue({.pause_until = kNow + 25h + 1s}, kNow), std::nullopt);
  EXPECT_EQ(
      PauseToContinue(
          {.pause_until = std::chrono::sys_seconds{std::chrono::seconds{Limits::max()}}}, kNow),
      std::nullopt);
  EXPECT_EQ(
      PauseToContinue(
          {.pause_until = std::chrono::sys_seconds{std::chrono::seconds{Limits::min()}}}, kNow),
      std::nullopt);
}

TEST(SavedStateTest, FileIsNextToTheConfig)
{
  EXPECT_EQ(SavedStatePathFor(std::filesystem::path("folder") / "config.json"),
            std::filesystem::path("folder") / "state.json");
}

class SavedStateFileTest : public ::testing::Test
{
protected:
  void TearDown() override { test::RemoveTestDir(dir_); }

  std::filesystem::path dir_ = test::MakeTestDir("saved_state");
  std::filesystem::path path_ = dir_ / L"\u65e5\u672c" / "state.json";
};

TEST_F(SavedStateFileTest, WritesAndLoadsInANewFolder)
{
  const SavedState state{.pause_until = kNow + 1h};

  EXPECT_FALSE(WriteSavedState(path_, state));
  EXPECT_EQ(LoadSavedState(path_), state);

  EXPECT_FALSE(WriteSavedState(path_, {}));
  EXPECT_EQ(LoadSavedState(path_), SavedState{});
}

TEST_F(SavedStateFileTest, MissingOrBrokenFileIsAnEmptyState)
{
  EXPECT_EQ(LoadSavedState(dir_ / "state.json"), SavedState{});

  std::ofstream(dir_ / "state.json") << "not json";
  EXPECT_EQ(LoadSavedState(dir_ / "state.json"), SavedState{});
}

TEST_F(SavedStateFileTest, WritingReportsAnError)
{
  // A file is in the way of the folder.
  std::ofstream(dir_ / "blocked") << "x";
  EXPECT_TRUE(WriteSavedState(dir_ / "blocked" / "state.json", {}));
}

}  // namespace
}  // namespace blinkbreak
