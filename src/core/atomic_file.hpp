// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file atomic_file.hpp
/// @brief Replaces a file so that a crash never leaves it half written.

#pragma once

#include <filesystem>
#include <string_view>
#include <system_error>

namespace blinkbreak
{

/// @brief Replaces @p path with @p text.
///
/// The text goes to a temporary file next to it first (the name with ".tmp" added), which is
/// flushed to the disk and then renamed over @p path, so a crash or power loss during the write
/// leaves the old file or the new one, never a truncated one. On Windows the path is passed as
/// UTF-16, so any folder name works. The folder must exist.
/// @return An empty error code on success.
[[nodiscard]] std::error_code WriteFileAtomically(const std::filesystem::path& path,
                                                  std::string_view text);

}  // namespace blinkbreak
