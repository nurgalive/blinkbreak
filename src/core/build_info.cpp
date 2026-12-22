// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file build_info.cpp
/// @brief Build date and commit, from the header that cmake/BlinkBreakBuildInfo.cmake writes.

#include "core/build_info.hpp"

// The only file that includes the generated header, so only this file recompiles when it changes.
#include "build_info_generated.hpp"

namespace blinkbreak
{

std::string_view BuildDate()
{
  return BLINKBREAK_BUILD_DATE;
}

std::string_view BuildCommit()
{
  return BLINKBREAK_BUILD_COMMIT;
}

}  // namespace blinkbreak
