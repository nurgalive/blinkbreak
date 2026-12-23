// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

#include "config_manager.hpp"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

#include "atomic_file.hpp"
#include "blinkbreak/path_text.hpp"
#include "local_time.hpp"

namespace blinkbreak
{
namespace
{

const AppConfig& DefaultConfig()
{
  static const AppConfig kDefaultConfig = ConfigManager::GetDefault();
  return kDefaultConfig;
}

/// Logs every setting in @p file that @p known lacks.
void LogUnknownKeys(const glz::generic& file, const glz::generic& known, const std::string& prefix)
{
  if (!file.is_object() || !known.is_object())
  {
    return;
  }
  for (const auto& [key, value] : file.get_object())
  {
    if (!known.contains(key))
    {
      spdlog::warn("Configuration: ignoring the unknown setting '{}'", prefix + key);
    }
  }
}

/// Logs every setting in @p file that @p known, the config as this version writes it, lacks. The
/// config has sections with settings in them, and nothing deeper.
void LogUnknownSettings(const glz::generic& file, const glz::generic& known)
{
  LogUnknownKeys(file, known, "");
  if (!file.is_object() || !known.is_object())
  {
    return;
  }
  for (const auto& [name, section] : known.get_object())
  {
    if (file.contains(name))
    {
      LogUnknownKeys(file.at(name), section, name + ".");
    }
  }
}

/// Reads @p json over the values in @p config. Unknown settings are logged, not an error: they
/// come from a newer version or a typing mistake, and must not cost the user the other settings.
glz::error_ctx ReadConfig(AppConfig& config, const std::string& json)
{
  // Almost every file has only known settings, so the slower search for the others runs only when
  // this strict read finds one.
  AppConfig strict = config;
  const auto strict_error = glz::read_json(strict, json);
  if (!strict_error)
  {
    config = std::move(strict);
    return strict_error;
  }
  if (strict_error.ec != glz::error_code::unknown_key)
  {
    return strict_error;
  }

  const auto error = glz::read<glz::opts{.error_on_unknown_keys = false}>(config, json);
  if (error)
  {
    return error;
  }

  glz::generic file;
  glz::generic known;
  std::string written;
  if (!glz::read_json(file, json) && !glz::write_json(config, written) &&
      !glz::read_json(known, written))
  {
    LogUnknownSettings(file, known);
  }
  return error;
}

void ResetTiming(BreakConfig& config, const BreakConfig& defaults)
{
  config.interval = defaults.interval;
  config.duration = defaults.duration;
}

}  // namespace

ConfigManager::ConfigManager()
{
  spdlog::debug("ConfigManager initialized");
}

ConfigResult<AppConfig> ConfigManager::Load(const std::filesystem::path& path)
{
  spdlog::info("Loading configuration from: {}", PathToUtf8(path));

  if (!std::filesystem::exists(path))
  {
    return std::unexpected(
        ConfigError{.message = "Configuration file not found", .field = PathToUtf8(path)});
  }

  // std::ifstream takes the path as UTF-16 on Windows; glz::read_file_json would need a narrow
  // name, which cannot hold every user folder name.
  std::ifstream file(path, std::ios::binary);
  if (!file)
  {
    return std::unexpected(
        ConfigError{.message = "Cannot open configuration file", .field = PathToUtf8(path)});
  }
  const std::string buffer{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};

  AppConfig config = GetDefault();
  const auto error = ReadConfig(config, buffer);
  if (error)
  {
    return std::unexpected(
        ConfigError{.message = "Failed to parse configuration: " + glz::format_error(error, buffer),
                    .field = PathToUtf8(path)});
  }

  spdlog::debug("Configuration loaded successfully");
  return config;
}

ConfigResult<void> ConfigManager::Save(const AppConfig& config,
                                       const std::filesystem::path& path) const
{
  spdlog::info("Saving configuration to: {}", PathToUtf8(path));

  auto errors = Validate(config);
  if (!errors.empty())
  {
    return std::unexpected(
        ConfigError{.message = "Configuration validation failed: " + errors[0].message,
                    .field = errors[0].field});
  }

  auto parent = path.parent_path();
  if (!parent.empty() && !std::filesystem::exists(parent))
  {
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    if (ec)
    {
      return std::unexpected(ConfigError{.message = "Failed to create directory: " + ec.message(),
                                         .field = PathToUtf8(parent)});
    }
  }

  std::string buffer;
  auto error = glz::write_json(config, buffer);
  if (error)
  {
    return std::unexpected(ConfigError{.message = "Failed to save configuration (error code: " +
                                                  std::to_string(static_cast<int>(error.ec)) + ")",
                                       .field = PathToUtf8(path)});
  }

  if (const auto write_error = WriteFileAtomically(path, buffer))
  {
    return std::unexpected(
        ConfigError{.message = "Failed to save configuration: " + write_error.message(),
                    .field = PathToUtf8(path)});
  }

  spdlog::debug("Configuration saved successfully");
  return {};
}

std::vector<ConfigError> ConfigManager::Validate(const AppConfig& config) const
{
  std::vector<ConfigError> errors;

  auto short_errors = ValidateBreakConfig(config.short_break, "short_break");
  errors.insert(errors.end(), short_errors.begin(), short_errors.end());

  auto long_errors = ValidateBreakConfig(config.long_break, "long_break");
  errors.insert(errors.end(), long_errors.begin(), long_errors.end());

  if (config.idle.enabled && config.idle.threshold <= Duration::zero())
  {
    errors.push_back(
        {.message = "Idle threshold must be positive when enabled", .field = "idle.threshold"});
  }

  if (config.idle.reset_short_on_idle && config.idle.reset_short_threshold <= Duration::zero())
  {
    errors.push_back(
        {.message = "Reset short break on idle threshold must be positive when enabled",
         .field = "idle.reset_short_threshold"});
  }

  if (config.idle.reset_short_on_idle && config.idle.enabled &&
      config.idle.reset_short_threshold <= config.idle.threshold)
  {
    errors.push_back(
        {.message = "Reset short break on idle threshold should be greater than idle threshold",
         .field = "idle.reset_short_threshold"});
  }

  if (config.idle.reset_long_on_idle && config.idle.reset_long_threshold <= Duration::zero())
  {
    errors.push_back({.message = "Reset long break on idle threshold must be positive when enabled",
                      .field = "idle.reset_long_threshold"});
  }

  if (config.idle.reset_long_on_idle && config.idle.enabled &&
      config.idle.reset_long_threshold <= config.idle.threshold)
  {
    errors.push_back(
        {.message = "Reset long break on idle threshold should be greater than idle threshold",
         .field = "idle.reset_long_threshold"});
  }

  if (config.notification.enabled && config.notification.warning_time < Duration::zero())
  {
    errors.push_back(
        {.message = "Warning time cannot be negative", .field = "notification.warning_time"});
  }

  if (config.overlay.opacity < 0.0f || config.overlay.opacity > 1.0f)
  {
    errors.push_back(
        {.message = "Opacity must be between 0.0 and 1.0", .field = "overlay.opacity"});
  }

  if (config.overlay.allow_snooze && config.overlay.snooze_duration <= Duration::zero())
  {
    errors.push_back({.message = "Snooze duration must be positive when snooze is allowed",
                      .field = "overlay.snooze_duration"});
  }

  if (!ParseTimeOfDay(config.pause.tomorrow_starts_at))
  {
    errors.push_back(
        {.message = "Must be a time of day such as 06:00", .field = "pause.tomorrow_starts_at"});
  }

  if (config.short_break.enabled && config.long_break.enabled)
  {
    if (config.long_break.interval <= config.short_break.interval)
    {
      errors.push_back(
          {.message = "Long break interval should be greater than short break interval",
           .field = "long_break.interval"});
    }
  }

  return errors;
}

std::vector<ConfigError> ConfigManager::Repair(AppConfig& config) const
{
  const AppConfig& defaults = DefaultConfig();
  auto errors = Validate(config);
  for (const auto& [message, field] : errors)
  {
    if (field == "short_break.messages")
    {
      config.short_break.messages = defaults.short_break.messages;
    }
    else if (field == "long_break.messages")
    {
      config.long_break.messages = defaults.long_break.messages;
    }
    else if (field.starts_with("short_break."))
    {
      ResetTiming(config.short_break, defaults.short_break);
    }
    else if (field.starts_with("long_break."))
    {
      ResetTiming(config.long_break, defaults.long_break);
    }
    else if (field.starts_with("idle."))
    {
      config.idle.threshold = defaults.idle.threshold;
      config.idle.reset_short_threshold = defaults.idle.reset_short_threshold;
      config.idle.reset_long_threshold = defaults.idle.reset_long_threshold;
    }
    else if (field == "notification.warning_time")
    {
      config.notification.warning_time = defaults.notification.warning_time;
    }
    else if (field == "overlay.opacity")
    {
      config.overlay.opacity = defaults.overlay.opacity;
    }
    else if (field == "overlay.snooze_duration")
    {
      config.overlay.snooze_duration = defaults.overlay.snooze_duration;
    }
    else if (field == "pause.tomorrow_starts_at")
    {
      config.pause.tomorrow_starts_at = defaults.pause.tomorrow_starts_at;
    }
  }

  // The default of one break can still clash with the other one, which was fine on its own.
  if (!errors.empty() && !Validate(config).empty())
  {
    ResetTiming(config.short_break, defaults.short_break);
    ResetTiming(config.long_break, defaults.long_break);
  }
  return errors;
}

std::error_code ConfigManager::KeepBrokenCopy(const std::filesystem::path& path)
{
  std::filesystem::path copy = path;
  copy += ".broken";
  std::error_code ec;
  std::filesystem::copy_file(path, copy, std::filesystem::copy_options::overwrite_existing, ec);
  return ec;
}

AppConfig ConfigManager::GetDefault()
{
  AppConfig config;

  config.short_break.enabled = true;
  config.short_break.interval = Duration(600);
  config.short_break.duration = Duration(20);
  config.short_break.messages = {"Look away from the screen", "Focus on something 20 feet away",
                                 "Blink slowly 10 times", "Close your eyes and relax"};
  config.short_break.rotate_messages = true;

  config.long_break.enabled = true;
  config.long_break.interval = Duration(3600);
  config.long_break.duration = Duration(300);
  config.long_break.messages = {"Time for a longer break!", "Stand up and stretch",
                                "Take a short walk", "Hydrate yourself"};
  config.long_break.rotate_messages = true;

  config.idle.enabled = true;
  config.idle.threshold = Duration(180);
  config.idle.pause_on_idle = true;
  config.idle.show_timer = false;
  config.idle.reset_short_on_idle = true;
  config.idle.reset_short_threshold = Duration(1200);  // 20 minutes
  config.idle.reset_long_on_idle = true;
  config.idle.reset_long_threshold = Duration(1200);  // 20 minutes

  config.notification.enabled = true;
  config.notification.warning_time = Duration(30);
  config.notification.respect_dnd = true;
  config.notification.respect_fullscreen = false;
  config.notification.hold_during_calls = true;
  config.notification.calls_ignored_apps = {};

  config.theme.follow_system = true;
  config.theme.dark_mode = false;

  config.overlay.opacity = 0.7f;
  config.overlay.show_on_all_monitors = true;
  config.overlay.allow_skip = true;
  config.overlay.allow_snooze = true;
  config.overlay.snooze_duration = Duration(300);

  config.sound.enabled = false;
  config.sound.break_end = "chime";
  config.pause.tomorrow_starts_at = "06:00";
  config.statistics.enabled = true;

  config.start_minimized = false;
  config.auto_start = true;

  return config;
}

std::filesystem::path ConfigManager::GetDefaultPath()
{
#ifdef _WIN32
  // The wide variable keeps characters outside the ANSI code page, which std::getenv replaces
  // with '?' (a user folder named in Cyrillic or Chinese on a Western Windows, for example).
  wchar_t* appdata = nullptr;
  std::size_t length = 0;
  if (_wdupenv_s(&appdata, &length, L"APPDATA") == 0 && appdata != nullptr)
  {
    const std::unique_ptr<wchar_t, decltype(&std::free)> owner(appdata, &std::free);
    if (*appdata != L'\0')
    {
      return std::filesystem::path(appdata) / L"BlinkBreak" / L"config.json";
    }
  }
  return std::filesystem::path("config.json");
#else
  const char* home = std::getenv("HOME");
  if (home)
  {
    return std::filesystem::path(home) / ".config" / "blinkbreak" / "config.json";
  }
  return std::filesystem::path("config.json");
#endif
}

ConfigResult<AppConfig> ConfigManager::ParseJson(const std::string& json_string)
{
  AppConfig config = GetDefault();
  const auto error = ReadConfig(config, json_string);
  if (error)
  {
    return std::unexpected(ConfigError{
        .message = "JSON parse error: " + glz::format_error(error, json_string), .field = ""});
  }

  // Ensure messages are not empty if they were cleared by JSON
  if (config.short_break.messages.empty())
  {
    config.short_break.messages = GetDefault().short_break.messages;
  }
  if (config.long_break.messages.empty())
  {
    config.long_break.messages = GetDefault().long_break.messages;
  }

  spdlog::debug("Configuration parsed successfully");
  return config;
}

std::string ConfigManager::ToJson(const AppConfig& config) const
{
  auto json = glz::write_json(config);
  if (!json)
  {
    spdlog::error("Failed to serialize configuration to JSON (error code: {})",
                  static_cast<int>(json.error().ec));
    return {};
  }

  return std::move(json).value();
}

std::vector<ConfigError> ConfigManager::ValidateBreakConfig(const BreakConfig& config,
                                                            const std::string& name) const
{
  std::vector<ConfigError> errors;

  if (!config.enabled)
  {
    return errors;
  }

  if (config.interval <= Duration::zero())
  {
    errors.push_back({.message = "Break interval must be positive", .field = name + ".interval"});
  }

  if (config.duration <= Duration::zero())
  {
    errors.push_back({.message = "Break duration must be positive", .field = name + ".duration"});
  }

  if (config.duration >= config.interval)
  {
    errors.push_back(
        {.message = "Break duration must be less than interval", .field = name + ".duration"});
  }

  if (config.messages.empty())
  {
    errors.push_back({.message = "At least one message is required", .field = name + ".messages"});
  }

  return errors;
}

}  // namespace blinkbreak
