// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file system_tests.hpp
/// @brief Opt-in switch for tests that touch the real system.

#ifndef BLINKBREAK_TESTS_SUPPORT_SYSTEM_TESTS_HPP
#define BLINKBREAK_TESTS_SUPPORT_SYSTEM_TESTS_HPP

#include <cstdlib>

namespace blinkbreak::testing
{

/// @brief Name of the environment variable that turns on SystemTestsEnabled().
inline constexpr const char* kSystemTestsVariable = "BLINKBREAK_SYSTEM_TESTS";

/// @brief Whether tests may show real toasts or run the DND probe.
///
/// Off by default, so `ctest` leaves the desktop alone. Set BLINKBREAK_SYSTEM_TESTS to any
/// non-empty value except `0` to run them.
/// @code
/// if (!SystemTestsEnabled())
/// {
///   GTEST_SKIP() << "Shows a real toast; set BLINKBREAK_SYSTEM_TESTS=1 to run it";
/// }
/// @endcode
[[nodiscard]] inline bool SystemTestsEnabled()
{
  const char* value = std::getenv(kSystemTestsVariable);
  return value != nullptr && value[0] != '\0' && value[0] != '0';
}

}  // namespace blinkbreak::testing

#endif  // BLINKBREAK_TESTS_SUPPORT_SYSTEM_TESTS_HPP
