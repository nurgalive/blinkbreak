// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file logging.cpp
/// @brief Implementation of the application logger setup.

#include "logging.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <exception>
#include <format>
#include <type_traits>
#include <utility>
#include <vector>

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include "blinkbreak/path_text.hpp"
#include "config_manager.hpp"

namespace blinkbreak
{

std::optional<spdlog::level::level_enum> ParseLogLevel(std::string_view text)
{
  std::string lower(text);
  std::ranges::transform(lower, lower.begin(),
                         [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

  static constexpr std::array<std::pair<std::string_view, spdlog::level::level_enum>, 9> kNames{{
      {"trace", spdlog::level::trace},
      {"debug", spdlog::level::debug},
      {"info", spdlog::level::info},
      {"warn", spdlog::level::warn},
      {"warning", spdlog::level::warn},
      {"error", spdlog::level::err},
      {"err", spdlog::level::err},
      {"critical", spdlog::level::critical},
      {"off", spdlog::level::off},
  }};
  for (const auto& [name, level] : kNames)
  {
    if (lower == name)
    {
      return level;
    }
  }
  return std::nullopt;
}

spdlog::level::level_enum DefaultLogLevel()
{
#ifdef NDEBUG
  return spdlog::level::info;
#else
  return spdlog::level::debug;
#endif
}

std::filesystem::path GetDefaultLogPath()
{
  return ConfigManager::GetDefaultPath().parent_path() / "logs" / "blinkbreak.log";
}

std::shared_ptr<spdlog::logger> CreateAppLogger(const LogSettings& settings, std::string* error)
{
  std::vector<spdlog::sink_ptr> sinks;

  if (!settings.file.empty())
  {
    try
    {
      if (settings.file.has_parent_path())
      {
        std::filesystem::create_directories(settings.file.parent_path());
      }
      // spdlog is built with SPDLOG_WCHAR_FILENAMES on Windows, so it takes the UTF-16 path and
      // opens a file in any user folder. path::string() would go through the ANSI code page.
      static_assert(std::is_same_v<spdlog::filename_t, std::filesystem::path::string_type>,
                    "spdlog must take native file names (SPDLOG_WCHAR_FILENAMES on Windows)");
      sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
          settings.file.native(), kMaxLogFileSize, kMaxRotatedLogFiles));
    }
    catch (const std::exception& e)
    {
      if (error != nullptr)
      {
        *error = std::format("Cannot open log file {}: {}", PathToUtf8(settings.file), e.what());
      }
    }
  }

  if (settings.console)
  {
    sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
  }

  auto logger = std::make_shared<spdlog::logger>("blinkbreak", sinks.begin(), sinks.end());
  logger->set_level(settings.level);
  logger->flush_on(spdlog::level::warn);
  return logger;
}

}  // namespace blinkbreak
