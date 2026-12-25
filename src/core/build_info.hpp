// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file build_info.hpp
/// @brief Where this build came from, for the About section.

#ifndef BLINKBREAK_CORE_BUILD_INFO_HPP
#define BLINKBREAK_CORE_BUILD_INFO_HPP

#include <string_view>

namespace blinkbreak
{

/// @brief The day the build ran, as YYYY-MM-DD.
[[nodiscard]] std::string_view BuildDate();

/// @brief The short hash of the commit the build came from.
/// @details Ends in "-dirty" when tracked files had uncommitted changes. "unknown" when the build
/// ran outside a git checkout or without git.
[[nodiscard]] std::string_view BuildCommit();

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_BUILD_INFO_HPP
