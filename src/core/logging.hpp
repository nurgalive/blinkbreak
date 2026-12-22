// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file logging.hpp
/// @brief Log level parsing and the application logger (rotating log file, optional console).

#ifndef BLINKBREAK_CORE_LOGGING_HPP
#define BLINKBREAK_CORE_LOGGING_HPP

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <spdlog/common.h>
#include <spdlog/logger.h>

namespace blinkbreak
{

/// @brief Largest size of one log file before it rotates.
inline constexpr std::size_t kMaxLogFileSize = std::size_t{1024} * 1024;

/// @brief Number of rotated log files kept next to the current one.
inline constexpr std::size_t kMaxRotatedLogFiles = 3;

/// @brief Environment variable that sets the log level when `--log-level` is not given.
inline constexpr const char* kLogLevelEnvironmentVariable = "BLINKBREAK_LOG_LEVEL";

/// @brief Where and how much the application logs.
struct LogSettings
{
  spdlog::level::level_enum level = spdlog::level::info;  ///< Lowest level that is written.
  std::filesystem::path file;  ///< Log file; empty for no file. Its folder is created.
  bool console = false;        ///< Also write to stdout.
};

/// @brief Parses a log level name, case-insensitively.
/// @param text One of trace, debug, info, warn (or warning), error (or err), critical, off.
/// @return The level, or std::nullopt for any other text.
[[nodiscard]] std::optional<spdlog::level::level_enum> ParseLogLevel(std::string_view text);

/// @brief The level used when neither the command line nor the environment sets one.
/// @return debug in builds without NDEBUG, info otherwise.
[[nodiscard]] spdlog::level::level_enum DefaultLogLevel();

/// @brief The default log file: `logs/blinkbreak.log` in the folder that holds `config.json`.
/// @return The path, for example `%APPDATA%\BlinkBreak\logs\blinkbreak.log`.
[[nodiscard]] std::filesystem::path GetDefaultLogPath();

/// @brief Creates the application logger.
///
/// The file sink rotates at kMaxLogFileSize and keeps kMaxRotatedLogFiles old files. If the
/// file cannot be opened, the logger is created without it and `error` describes why.
/// @param settings Level, file and console choice.
/// @param error Set to a message when the log file could not be opened; may be null.
/// @return The logger. It flushes on warnings and more severe messages.
[[nodiscard]] std::shared_ptr<spdlog::logger> CreateAppLogger(const LogSettings& settings,
                                                              std::string* error = nullptr);

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_LOGGING_HPP
