// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file command_line.hpp
/// @brief Parses BlinkBreak's command-line arguments.

#ifndef BLINKBREAK_CORE_COMMAND_LINE_HPP
#define BLINKBREAK_CORE_COMMAND_LINE_HPP

#include <optional>
#include <span>
#include <string>
#include <vector>

#include <spdlog/common.h>

namespace blinkbreak
{

/// @brief Options read from the command line.
struct CommandLineOptions
{
  bool show_version = false;                           ///< `--version` or `-v`.
  std::optional<spdlog::level::level_enum> log_level;  ///< `--log-level <level>`.
  std::vector<std::string> errors;  ///< Unknown arguments and invalid values, one message each.
};

/// @brief Parses the arguments after the program name.
///
/// Accepts `--version` / `-v`, and `--log-level <level>` or `--log-level=<level>` with a level
/// that ParseLogLevel() understands. Unknown arguments and invalid values are reported in
/// `errors` and otherwise ignored, so a typo does not stop the app from starting.
/// @param args The arguments, without `argv[0]`.
/// @return The parsed options.
[[nodiscard]] CommandLineOptions ParseCommandLine(std::span<const std::string> args);

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_COMMAND_LINE_HPP
