/// @file settings_form.cpp
/// @brief Implementation of the settings form conversion.

#include "settings_form.hpp"

#include <cstdlib>
#include <limits>
#include <optional>
#include <utility>

namespace blinkbreak
{
namespace
{

constexpr Duration kSecond{1};
constexpr Duration kMinute{60};

constexpr float kOpaqueOpacity = 1.0f;
constexpr float kTranslucentOpacity = 0.7f;
/// The "opaque" switch is on for opacities above this.
constexpr float kOpaqueThreshold = 0.8f;

constexpr Duration kMinWarningTime{5};
constexpr Duration kMaxWarningTime{300};

std::string FormatDuration(Duration value, Duration unit)
{
  return std::to_string(value / unit);
}

bool IsOpaque(float opacity)
{
  return opacity > kOpaqueThreshold;
}

std::optional<int> ParsePositiveInt(const std::string& text)
{
  if (text.empty())
  {
    return std::nullopt;
  }

  char* end = nullptr;
  const long value = std::strtol(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != '\0')
  {
    return std::nullopt;
  }
  if (value <= 0 || value > (std::numeric_limits<int>::max)())
  {
    return std::nullopt;
  }

  return static_cast<int>(value);
}

/// Reads a duration field shown in @p unit. A field that still shows @p current keeps it, so a
/// value that is not a whole number of @p unit is not rounded.
Duration ReadDuration(const std::string& text, Duration current, Duration unit, const char* field,
                      std::vector<ConfigError>& errors)
{
  if (text == FormatDuration(current, unit))
  {
    return current;
  }

  const auto value = ParsePositiveInt(text);
  if (!value)
  {
    errors.push_back({.message = "Must be a positive integer.", .field = field});
    return current;
  }
  return *value * unit;
}

}  // namespace

SettingsForm MakeSettingsForm(const AppConfig& config)
{
  return {
      .short_interval_minutes = FormatDuration(config.short_break.interval, kMinute),
      .short_duration_seconds = FormatDuration(config.short_break.duration, kSecond),
      .long_interval_minutes = FormatDuration(config.long_break.interval, kMinute),
      .long_duration_seconds = FormatDuration(config.long_break.duration, kSecond),
      .snooze_duration_minutes = FormatDuration(config.overlay.snooze_duration, kMinute),
      .overlay_all_monitors = config.overlay.show_on_all_monitors,
      .overlay_opaque = IsOpaque(config.overlay.opacity),
      .theme_follow_system = config.theme.follow_system,
      .theme_dark_mode = config.theme.dark_mode,
      .notification_enabled = config.notification.enabled,
      .notification_warning_seconds = FormatDuration(config.notification.warning_time, kSecond),
      .notification_respect_dnd = config.notification.respect_dnd,
      .notification_respect_fullscreen = config.notification.respect_fullscreen,
      .idle_enabled = config.idle.enabled,
      .idle_threshold_minutes = FormatDuration(config.idle.threshold, kMinute),
      .idle_pause_on_idle = config.idle.pause_on_idle,
      .idle_show_timer = config.idle.show_timer,
      .idle_reset_short_on_idle = config.idle.reset_short_on_idle,
      .idle_reset_short_threshold_minutes =
          FormatDuration(config.idle.reset_short_threshold, kMinute),
      .idle_reset_long_on_idle = config.idle.reset_long_on_idle,
      .idle_reset_long_threshold_minutes =
          FormatDuration(config.idle.reset_long_threshold, kMinute),
  };
}

std::expected<AppConfig, std::vector<ConfigError>> ApplySettingsForm(const AppConfig& current,
                                                                     const SettingsForm& form)
{
  std::vector<ConfigError> errors;
  const auto read =
      [&errors](const std::string& text, Duration value, Duration unit, const char* field)
  { return ReadDuration(text, value, unit, field, errors); };

  AppConfig updated = current;
  updated.short_break.interval = read(form.short_interval_minutes, current.short_break.interval,
                                      kMinute, "short_break.interval");
  updated.short_break.duration = read(form.short_duration_seconds, current.short_break.duration,
                                      kSecond, "short_break.duration");
  updated.long_break.interval =
      read(form.long_interval_minutes, current.long_break.interval, kMinute, "long_break.interval");
  updated.long_break.duration =
      read(form.long_duration_seconds, current.long_break.duration, kSecond, "long_break.duration");
  updated.overlay.snooze_duration =
      read(form.snooze_duration_minutes, current.overlay.snooze_duration, kMinute,
           "overlay.snooze_duration");
  updated.notification.warning_time =
      read(form.notification_warning_seconds, current.notification.warning_time, kSecond,
           "notification.warning_time");
  updated.idle.threshold =
      read(form.idle_threshold_minutes, current.idle.threshold, kMinute, "idle.threshold");
  updated.idle.reset_short_threshold =
      read(form.idle_reset_short_threshold_minutes, current.idle.reset_short_threshold, kMinute,
           "idle.reset_short_threshold");
  updated.idle.reset_long_threshold =
      read(form.idle_reset_long_threshold_minutes, current.idle.reset_long_threshold, kMinute,
           "idle.reset_long_threshold");

  // Only a warning time the user entered is range-checked; one read from config.json is kept.
  const Duration warning_time = updated.notification.warning_time;
  if (warning_time != current.notification.warning_time &&
      (warning_time < kMinWarningTime || warning_time > kMaxWarningTime))
  {
    errors.push_back({.message = "Warning time must be between 5 and 300 seconds.",
                      .field = "notification.warning_time"});
  }

  // The switch only distinguishes opaque from translucent, so keep the exact opacity unless the
  // user flipped it.
  if (form.overlay_opaque != IsOpaque(current.overlay.opacity))
  {
    updated.overlay.opacity = form.overlay_opaque ? kOpaqueOpacity : kTranslucentOpacity;
  }

  updated.overlay.show_on_all_monitors = form.overlay_all_monitors;
  updated.theme.follow_system = form.theme_follow_system;
  updated.theme.dark_mode = form.theme_dark_mode;
  updated.notification.enabled = form.notification_enabled;
  updated.notification.respect_dnd = form.notification_respect_dnd;
  updated.notification.respect_fullscreen = form.notification_respect_fullscreen;
  updated.idle.enabled = form.idle_enabled;
  updated.idle.pause_on_idle = form.idle_pause_on_idle;
  updated.idle.show_timer = form.idle_show_timer;
  updated.idle.reset_short_on_idle = form.idle_reset_short_on_idle;
  updated.idle.reset_long_on_idle = form.idle_reset_long_on_idle;

  if (!errors.empty())
  {
    return std::unexpected(std::move(errors));
  }
  return updated;
}

}  // namespace blinkbreak
