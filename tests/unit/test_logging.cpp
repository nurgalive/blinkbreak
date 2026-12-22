// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_logging.cpp
/// @brief Unit tests for log level parsing and the application logger.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <gtest/gtest.h>

#include "core/config_manager.hpp"
#include "core/logging.hpp"

namespace blinkbreak
{
namespace
{

std::string ReadFile(const std::filesystem::path& path)
{
  std::ifstream file(path);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

TEST(LoggingTest, ParseLogLevelAcceptsSpdlogNamesAndAliases)
{
  EXPECT_EQ(ParseLogLevel("trace"), spdlog::level::trace);
  EXPECT_EQ(ParseLogLevel("debug"), spdlog::level::debug);
  EXPECT_EQ(ParseLogLevel("info"), spdlog::level::info);
  EXPECT_EQ(ParseLogLevel("warn"), spdlog::level::warn);
  EXPECT_EQ(ParseLogLevel("warning"), spdlog::level::warn);
  EXPECT_EQ(ParseLogLevel("error"), spdlog::level::err);
  EXPECT_EQ(ParseLogLevel("err"), spdlog::level::err);
  EXPECT_EQ(ParseLogLevel("critical"), spdlog::level::critical);
  EXPECT_EQ(ParseLogLevel("off"), spdlog::level::off);
}

TEST(LoggingTest, ParseLogLevelIgnoresCase)
{
  EXPECT_EQ(ParseLogLevel("Debug"), spdlog::level::debug);
  EXPECT_EQ(ParseLogLevel("WARN"), spdlog::level::warn);
}

TEST(LoggingTest, ParseLogLevelRejectsOtherText)
{
  EXPECT_FALSE(ParseLogLevel("").has_value());
  EXPECT_FALSE(ParseLogLevel("verbose").has_value());
  EXPECT_FALSE(ParseLogLevel("2").has_value());
  EXPECT_FALSE(ParseLogLevel(" info").has_value());
}

TEST(LoggingTest, DefaultLogLevelMatchesBuildType)
{
#ifdef NDEBUG
  EXPECT_EQ(DefaultLogLevel(), spdlog::level::info);
#else
  EXPECT_EQ(DefaultLogLevel(), spdlog::level::debug);
#endif
}

TEST(LoggingTest, DefaultLogPathIsNextToConfig)
{
  const auto log_path = GetDefaultLogPath();
  EXPECT_EQ(log_path.filename(), "blinkbreak.log");
  EXPECT_EQ(log_path.parent_path().filename(), "logs");
  EXPECT_EQ(log_path.parent_path().parent_path(), ConfigManager::GetDefaultPath().parent_path());
}

class AppLoggerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
    test_dir_ = std::filesystem::temp_directory_path() /
                (std::string("blinkbreak_logging_") + info->name());
    std::filesystem::remove_all(test_dir_);
  }

  void TearDown() override
  {
    std::error_code error;
    std::filesystem::remove_all(test_dir_, error);
  }

  std::filesystem::path test_dir_;
};

TEST_F(AppLoggerTest, CreatesFolderAndWritesMessagesAtOrAboveLevel)
{
  const auto file = test_dir_ / "logs" / "blinkbreak.log";
  std::string error;
  {
    auto logger = CreateAppLogger({.level = spdlog::level::info, .file = file}, &error);
    ASSERT_NE(logger, nullptr);
    EXPECT_EQ(logger->level(), spdlog::level::info);
    logger->debug("hidden debug line");
    logger->info("visible info line");
    logger->flush();
  }
  EXPECT_TRUE(error.empty()) << error;
  ASSERT_TRUE(std::filesystem::exists(file));
  const auto text = ReadFile(file);
  EXPECT_NE(text.find("visible info line"), std::string::npos);
  EXPECT_EQ(text.find("hidden debug line"), std::string::npos);
}

TEST_F(AppLoggerTest, WritesToAFolderOutsideTheAnsiCodePage)
{
  // No ANSI code page has the emoji, so a narrow file name could not reach this folder.
  const auto file = test_dir_ / std::filesystem::path(u8"Ж日\U0001F600") / "blinkbreak.log";
  std::string error;
  {
    auto logger = CreateAppLogger({.level = spdlog::level::info, .file = file}, &error);
    logger->info("unicode folder line");
    logger->flush();
  }
  EXPECT_TRUE(error.empty()) << error;
  EXPECT_NE(ReadFile(file).find("unicode folder line"), std::string::npos);
}

TEST_F(AppLoggerTest, AppendsToAnExistingFile)
{
  const auto file = test_dir_ / "blinkbreak.log";
  for (const char* message : {"first run", "second run"})
  {
    auto logger = CreateAppLogger({.level = spdlog::level::info, .file = file});
    logger->info(message);
    logger->flush();
  }
  const auto text = ReadFile(file);
  EXPECT_NE(text.find("first run"), std::string::npos);
  EXPECT_NE(text.find("second run"), std::string::npos);
}

TEST_F(AppLoggerTest, FlushesWarningsImmediately)
{
  const auto file = test_dir_ / "blinkbreak.log";
  auto logger = CreateAppLogger({.level = spdlog::level::info, .file = file});
  logger->warn("warning without explicit flush");
  EXPECT_NE(ReadFile(file).find("warning without explicit flush"), std::string::npos);
}

TEST_F(AppLoggerTest, ReportsAFileThatCannotBeOpenedAndStillReturnsALogger)
{
  // A regular file where the log folder should be makes create_directories fail.
  std::filesystem::create_directories(test_dir_);
  std::ofstream(test_dir_ / "blocker") << "not a folder";
  std::string error;
  auto logger = CreateAppLogger(
      {.level = spdlog::level::info, .file = test_dir_ / "blocker" / "a.log"}, &error);
  ASSERT_NE(logger, nullptr);
  EXPECT_TRUE(logger->sinks().empty());
  EXPECT_FALSE(error.empty());
}

TEST_F(AppLoggerTest, NoFileAndNoConsoleGivesALoggerWithoutSinks)
{
  auto logger = CreateAppLogger({.level = spdlog::level::warn});
  ASSERT_NE(logger, nullptr);
  EXPECT_TRUE(logger->sinks().empty());
  EXPECT_EQ(logger->level(), spdlog::level::warn);
}

}  // namespace
}  // namespace blinkbreak
