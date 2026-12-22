// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_command_line.cpp
/// @brief Unit tests for the command-line parser.

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "core/command_line.hpp"

namespace blinkbreak
{
namespace
{

CommandLineOptions Parse(const std::vector<std::string>& args)
{
  return ParseCommandLine(args);
}

TEST(CommandLineTest, NoArgumentsGiveDefaults)
{
  const auto options = Parse({});
  EXPECT_FALSE(options.show_version);
  EXPECT_FALSE(options.log_level.has_value());
  EXPECT_TRUE(options.errors.empty());
}

TEST(CommandLineTest, VersionLongAndShortForms)
{
  EXPECT_TRUE(Parse({"--version"}).show_version);
  EXPECT_TRUE(Parse({"-v"}).show_version);
}

TEST(CommandLineTest, LogLevelAsSeparateArgument)
{
  const auto options = Parse({"--log-level", "warn"});
  ASSERT_TRUE(options.log_level.has_value());
  EXPECT_EQ(*options.log_level, spdlog::level::warn);
  EXPECT_TRUE(options.errors.empty());
}

TEST(CommandLineTest, LogLevelWithEqualsSign)
{
  const auto options = Parse({"--log-level=TRACE"});
  ASSERT_TRUE(options.log_level.has_value());
  EXPECT_EQ(*options.log_level, spdlog::level::trace);
  EXPECT_TRUE(options.errors.empty());
}

TEST(CommandLineTest, InvalidLogLevelIsReportedAndIgnored)
{
  const auto options = Parse({"--log-level=loud"});
  EXPECT_FALSE(options.log_level.has_value());
  ASSERT_EQ(options.errors.size(), 1U);
  EXPECT_NE(options.errors[0].find("loud"), std::string::npos);
}

TEST(CommandLineTest, MissingLogLevelValueIsReported)
{
  const auto options = Parse({"--log-level"});
  EXPECT_FALSE(options.log_level.has_value());
  EXPECT_EQ(options.errors.size(), 1U);
}

TEST(CommandLineTest, UnknownArgumentsAreReportedWithoutStoppingParsing)
{
  const auto options = Parse({"--bogus", "--log-levelx", "--version"});
  EXPECT_TRUE(options.show_version);
  EXPECT_FALSE(options.log_level.has_value());
  EXPECT_EQ(options.errors.size(), 2U);
}

}  // namespace
}  // namespace blinkbreak
