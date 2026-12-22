// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file command_line.cpp
/// @brief Implementation of the command-line parser.

#include "command_line.hpp"

#include <format>
#include <string_view>

#include "logging.hpp"

namespace blinkbreak
{

namespace
{

constexpr std::string_view kLogLevelFlag = "--log-level";

void ApplyLogLevel(std::string_view value, CommandLineOptions& options)
{
  const auto level = ParseLogLevel(value);
  if (level)
  {
    options.log_level = level;
  }
  else
  {
    options.errors.push_back(
        std::format("Invalid {} value '{}' (use trace, debug, info, warn, error, critical or off)",
                    kLogLevelFlag, value));
  }
}

}  // namespace

CommandLineOptions ParseCommandLine(std::span<const std::string> args)
{
  CommandLineOptions options;
  for (std::size_t i = 0; i < args.size(); ++i)
  {
    const std::string_view arg = args[i];
    if (arg == "--version" || arg == "-v")
    {
      options.show_version = true;
    }
    else if (arg == kLogLevelFlag)
    {
      if (i + 1 < args.size())
      {
        ApplyLogLevel(args[++i], options);
      }
      else
      {
        options.errors.push_back(std::format("{} needs a value", kLogLevelFlag));
      }
    }
    else if (arg.starts_with(kLogLevelFlag) && arg.size() > kLogLevelFlag.size() &&
             arg[kLogLevelFlag.size()] == '=')
    {
      ApplyLogLevel(arg.substr(kLogLevelFlag.size() + 1), options);
    }
    else
    {
      options.errors.push_back(std::format("Unknown argument '{}'", arg));
    }
  }
  return options;
}

}  // namespace blinkbreak
