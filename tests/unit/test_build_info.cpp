// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_build_info.cpp
/// @brief Unit tests for the build date and commit shown on the About tab.

#include <regex>
#include <string>

#include <gtest/gtest.h>

#include "core/build_info.hpp"

namespace blinkbreak
{
namespace
{

/// @test The build date is a calendar date in ISO form.
TEST(BuildInfoTest, BuildDateIsAnIsoDate)
{
  const std::string date(BuildDate());

  EXPECT_TRUE(std::regex_match(date, std::regex(R"(\d{4}-\d{2}-\d{2})"))) << date;
}

/// @test The commit is a short hash, marked dirty for uncommitted changes, or "unknown" without
/// git.
TEST(BuildInfoTest, BuildCommitIsAShortHashOrUnknown)
{
  const std::string commit(BuildCommit());

  EXPECT_TRUE(commit == "unknown" || std::regex_match(commit, std::regex("[0-9a-f]{7}(-dirty)?")))
      << commit;
}

}  // namespace
}  // namespace blinkbreak
