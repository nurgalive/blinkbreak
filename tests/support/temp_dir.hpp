// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file temp_dir.hpp
/// @brief Temporary folders for tests that write files.

#ifndef BLINKBREAK_TESTS_SUPPORT_TEMP_DIR_HPP
#define BLINKBREAK_TESTS_SUPPORT_TEMP_DIR_HPP

#include <atomic>
#include <filesystem>
#include <string>
#include <string_view>

#ifdef _WIN32
  #include <process.h>
#else
  #include <unistd.h>
#endif

namespace blinkbreak::test
{

/// @brief Creates an empty folder that only the calling test uses.
///
/// The name holds the process id and a counter. With a fixed name, two test processes running at
/// the same time (ctest -j, GoogleTest shards) delete each other's files, and a virus scanner that
/// still holds a file of the previous test makes the next one fail.
inline std::filesystem::path MakeTestDir(std::string_view name)
{
  static std::atomic<int> counter{0};
#ifdef _WIN32
  const int process = _getpid();
#else
  const int process = getpid();
#endif
  auto dir = std::filesystem::temp_directory_path() /
             (std::string("blinkbreak_") + std::string(name) + "_" + std::to_string(process) + "_" +
              std::to_string(counter.fetch_add(1)));
  std::error_code ignored;
  std::filesystem::remove_all(dir, ignored);
  std::filesystem::create_directories(dir);
  return dir;
}

/// @brief Deletes a test's folder; a file that is still held open is left behind.
inline void RemoveTestDir(const std::filesystem::path& dir)
{
  std::error_code ignored;
  std::filesystem::remove_all(dir, ignored);
}

}  // namespace blinkbreak::test

#endif  // BLINKBREAK_TESTS_SUPPORT_TEMP_DIR_HPP
