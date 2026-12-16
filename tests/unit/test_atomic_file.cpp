/// @file test_atomic_file.cpp
/// @brief Unit tests for WriteFileAtomically().

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <gtest/gtest.h>

#include "core/atomic_file.hpp"

namespace blinkbreak
{
namespace
{

class AtomicFileTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    dir_ = std::filesystem::temp_directory_path() / "blinkbreak_atomic_file_test";
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
  }

  void TearDown() override { std::filesystem::remove_all(dir_); }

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

}  // namespace
}  // namespace blinkbreak
