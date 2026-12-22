// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file path_text.hpp
/// @brief Converts file system paths to UTF-8 text for logs and messages.

#ifndef BLINKBREAK_PATH_TEXT_HPP
#define BLINKBREAK_PATH_TEXT_HPP

#include <filesystem>
#include <string>

namespace blinkbreak
{

/// @brief Returns @p path as UTF-8, the encoding spdlog and Slint expect.
/// @details Use this instead of `path.string()` for anything shown to people. On Windows,
/// `path.string()` converts to the ANSI code page and throws `std::system_error` for a path with
/// characters the code page lacks, such as a user folder named in another script.
inline std::string PathToUtf8(const std::filesystem::path& path)
{
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

}  // namespace blinkbreak

#endif  // BLINKBREAK_PATH_TEXT_HPP
