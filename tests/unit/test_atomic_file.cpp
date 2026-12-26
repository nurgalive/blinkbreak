// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_atomic_file.cpp
/// @brief Unit tests for WriteFileAtomically().

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include "core/atomic_file.hpp"
#include "temp_dir.hpp"

namespace blinkbreak
{
namespace
{

class AtomicFileTest : public ::testing::Test
{
protected:
  void SetUp() override { dir_ = test::MakeTestDir("atomic_file"); }

  void TearDown() override { test::RemoveTestDir(dir_); }

  static std::string ReadAll(const std::filesystem::path& path)
  {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  }

  std::filesystem::path dir_;
};

TEST_F(AtomicFileTest, WritesANewFile)
{
  const auto path = dir_ / "new.json";

  EXPECT_FALSE(WriteFileAtomically(path, "{\"a\":1}"));

  EXPECT_EQ(ReadAll(path), "{\"a\":1}");
}

TEST_F(AtomicFileTest, ReplacesAnExistingFileAndLeavesNoTemporaryFile)
{
  const auto path = dir_ / "existing.json";
  std::ofstream(path) << "old text that is longer than the new one";

  EXPECT_FALSE(WriteFileAtomically(path, "new"));

  EXPECT_EQ(ReadAll(path), "new");
  EXPECT_FALSE(std::filesystem::exists(dir_ / "existing.json.tmp"));
}

TEST_F(AtomicFileTest, FailsInAMissingFolder)
{
  const auto path = dir_ / "missing" / "file.json";

  EXPECT_TRUE(WriteFileAtomically(path, "text"));

  EXPECT_FALSE(std::filesystem::exists(path));
}

TEST_F(AtomicFileTest, WritesToAFolderNameOutsideTheAnsiCodePage)
{
  const auto folder = dir_ / std::filesystem::path(u8"папка");
  std::filesystem::create_directories(folder);

  EXPECT_FALSE(WriteFileAtomically(folder / "file.json", "text"));

  EXPECT_EQ(ReadAll(folder / "file.json"), "text");
}

// A virus scanner opens files right after they were written, and Windows then denies the rename.
TEST_F(AtomicFileTest, WaitsForAProgramThatHoldsTheFileForAMoment)
{
  const auto path = dir_ / "held.json";
  std::ofstream(path) << "old";
  std::ifstream reader(path);
  ASSERT_TRUE(reader.is_open());
  std::thread scanner(
      [&reader]
      {
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        reader.close();
      });

  const auto error = WriteFileAtomically(path, "new");
  scanner.join();

  EXPECT_FALSE(error) << error.message();
  EXPECT_EQ(ReadAll(path), "new");
}

// The old file stays whole, and the error arrives instead of an endless wait.
TEST_F(AtomicFileTest, GivesUpOnAFileThatStaysHeld)
{
#ifndef _WIN32
  GTEST_SKIP() << "Only Windows refuses to replace an open file.";
#endif
  const auto path = dir_ / "held.json";
  std::ofstream(path) << "old";
  std::ifstream reader(path);
  ASSERT_TRUE(reader.is_open());

  EXPECT_TRUE(WriteFileAtomically(path, "new"));

  reader.close();
  EXPECT_EQ(ReadAll(path), "old");
  EXPECT_FALSE(std::filesystem::exists(dir_ / "held.json.tmp"));
}

}  // namespace
}  // namespace blinkbreak
