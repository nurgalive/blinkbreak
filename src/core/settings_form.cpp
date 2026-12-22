// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file settings_form.cpp
/// @brief Implementation of the settings form conversion.

#include "settings_form.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <limits>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

#include "break_sounds.hpp"
#include "local_time.hpp"

namespace blinkbreak
{
namespace
{

constexpr Duration kSecond{1};
constexpr Duration kMinute{60};

constexpr Duration kMinWarningTime{5};
constexpr Duration kMaxWarningTime{300};

/// A longer message could push the buttons off the break screen.
constexpr std::ptrdiff_t kMaxMessageLength = 200;

/// Shows @p value as a number of @p unit. A minute field shows a value that is not a whole
/// number of minutes as minutes:seconds, so 8 s reads "0:08" and 90 s reads "1:30".
std::string FormatDuration(Duration value, Duration unit)
{
  if (unit == kMinute && value % kMinute != Duration::zero())
  {
    return std::format("{}:{:02}", value / kMinute, (value % kMinute).count());
  }
  return std::to_string(value / unit);
}

/// The opacity as the dimming slider shows it: a whole percentage.
int OpacityPercent(float opacity)
{
  return static_cast<int>(std::lround(opacity * 100.0F));
}

std::optional<int> ParsePositiveInt(const std::string& text)
{
  if (text.empty())
  {
    return std::nullopt;
  }

  char* end = nullptr;
  const auto value = std::strtol(text.c_str(), &end, 10);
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

/// Parses a non-empty string of decimal digits, without a sign or spaces, that fits in an int.
std::optional<int> ParseDigits(std::string_view text)
{
  int value = 0;
  if (text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos ||
      std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc{})
  {
    return std::nullopt;
  }
  return value;
}

/// Parses a minute field as a positive duration: whole minutes ("10"), or minutes:seconds with
/// two digits of seconds ("1:30", "0:08").
std::optional<Duration> ParseMinutes(const std::string& text)
{
  const auto colon = text.find(':');
  if (colon == std::string::npos)
  {
    const auto minutes = ParsePositiveInt(text);
    return minutes ? std::optional(*minutes * kMinute) : std::nullopt;
  }

  const std::string_view seconds_text = std::string_view(text).substr(colon + 1);
  const auto minutes = ParseDigits(std::string_view(text).substr(0, colon));
  const auto seconds = seconds_text.size() == 2 ? ParseDigits(seconds_text) : std::nullopt;
  if (!minutes || !seconds || *seconds >= 60)
  {
    return std::nullopt;
  }

  const Duration value = *minutes * kMinute + Duration(*seconds);
  return value > Duration::zero() ? std::optional(value) : std::nullopt;
}

/// Reads a duration field shown in @p unit. A field that still shows @p current keeps it without
/// parsing it again.
Duration ReadDuration(const std::string& text, Duration current, Duration unit, const char* field,
                      std::vector<ConfigError>& errors)
{
  if (text == FormatDuration(current, unit))
  {
    return current;
  }

  if (unit == kMinute)
  {
    const auto value = ParseMinutes(text);
    if (!value)
    {
      errors.push_back(
          {.message = "Must be minutes (10) or minutes:seconds (1:30).", .field = field});
      return current;
    }
    return *value;
  }

  const auto value = ParsePositiveInt(text);
  if (!value)
  {
    errors.push_back({.message = "Must be a positive integer.", .field = field});
    return current;
  }
  return *value * unit;
}

/// The number of characters in UTF-8 text: every byte but the continuation bytes.
std::ptrdiff_t CharacterCount(std::string_view text)
{
  return std::ranges::count_if(
      text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; });
}

/// Reads the messages of a break, one on each line. A text that still shows @p current keeps it,
/// so a message with a line break of its own, written by hand in config.json, is not split.
std::vector<std::string> ReadMessages(const std::string& text,
                                      const std::vector<std::string>& current, const char* field,
                                      std::vector<ConfigError>& errors)
{
  if (text == MessagesText(current))
  {
    return current;
  }

  constexpr std::string_view kSpaces = " \t\r";
  std::vector<std::string> messages;
  bool too_long = false;
  std::string_view rest = text;
  while (!rest.empty())
  {
    const auto end = rest.find('\n');
    std::string_view line = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);

    const auto first = line.find_first_not_of(kSpaces);
    if (first == std::string_view::npos)
    {
      continue;
    }
    line = line.substr(first, line.find_last_not_of(kSpaces) - first + 1);
    too_long = too_long || CharacterCount(line) > kMaxMessageLength;
    messages.emplace_back(line);
  }

  if (messages.empty())
  {
    errors.push_back({.message = "Enter at least one message.", .field = field});
    return current;
  }
  if (too_long)
  {
    errors.push_back(
        {.message = std::format("A message can have up to {} characters.", kMaxMessageLength),
         .field = field});
    return current;
  }
  return messages;
}

/// Reads a time of day. A field that still shows @p current keeps it.
std::string ReadTimeOfDay(const std::string& text, const std::string& current, const char* field,
                          std::vector<ConfigError>& errors)
{
  if (text == current)
  {
    return current;
  }
  const auto time_of_day = ParseTimeOfDay(text);
  if (!time_of_day)
  {
    errors.push_back({.message = "Must be a time of day such as 06:00.", .field = field});
    return current;
  }
  return FormatTimeOfDay(*time_of_day);
}

}  // namespace

std::string MessagesText(const std::vector<std::string>& messages)
{
  std::string text;
  for (const std::string& message : messages)
  {
    if (!text.empty())
    {
      text += '\n';
    }
    text += message;
  }
  return text;
}

SettingsForm MakeSettingsForm(const AppConfig& config)
{
  return {
      .short_enabled = config.short_break.enabled,
      .short_interval_minutes = FormatDuration(config.short_break.interval, kMinute),
      .short_duration_seconds = FormatDuration(config.short_break.duration, kSecond),
      .short_messages = MessagesText(config.short_break.messages),
      .long_enabled = config.long_break.enabled,
      .long_interval_minutes = FormatDuration(config.long_break.interval, kMinute),
      .long_duration_minutes = FormatDuration(config.long_break.duration, kMinute),
      .long_messages = MessagesText(config.long_break.messages),
      .snooze_duration_minutes = FormatDuration(config.overlay.snooze_duration, kMinute),
      .overlay_all_monitors = config.overlay.show_on_all_monitors,
      .overlay_dimming_percent = OpacityPercent(config.overlay.opacity),
      .overlay_allow_skip = config.overlay.allow_skip,
      .overlay_allow_snooze = config.overlay.allow_snooze,
      .sound_enabled = config.sound.enabled,
      .sound_index = BreakSoundIndex(config.sound.break_end),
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
      .start_minimized = config.start_minimized,
      .auto_start = config.auto_start,
      .tomorrow_starts_at = config.pause.tomorrow_starts_at,
      .statistics_enabled = config.statistics.enabled,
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
      read(form.long_duration_minutes, current.long_break.duration, kMinute, "long_break.duration");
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

  updated.short_break.messages = ReadMessages(form.short_messages, current.short_break.messages,
                                              "short_break.messages", errors);
  updated.long_break.messages =
      ReadMessages(form.long_messages, current.long_break.messages, "long_break.messages", errors);
  updated.pause.tomorrow_starts_at =
      ReadTimeOfDay(form.tomorrow_starts_at, current.pause.tomorrow_starts_at,
                    "pause.tomorrow_starts_at", errors);

  // Only a warning time the user entered is range-checked; one read from config.json is kept.
  const Duration warning_time = updated.notification.warning_time;
  if (warning_time != current.notification.warning_time &&
      (warning_time < kMinWarningTime || warning_time > kMaxWarningTime))
  {
    errors.push_back({.message = "Warning time must be between 5 and 300 seconds.",
                      .field = "notification.warning_time"});
  }

  // The slider shows whole percentages, so an opacity like 0.853 is kept until the user moves it.
  const int dimming = form.overlay_dimming_percent;
  if (dimming != OpacityPercent(current.overlay.opacity))
  {
    if (dimming < 0 || dimming > 100)
    {
      errors.push_back(
          {.message = "Dimming must be between 0 and 100 percent.", .field = "overlay.opacity"});
    }
    else
    {
      updated.overlay.opacity = static_cast<float>(dimming) / 100.0F;
    }
  }

  updated.short_break.enabled = form.short_enabled;
  updated.long_break.enabled = form.long_enabled;
  updated.overlay.show_on_all_monitors = form.overlay_all_monitors;
  updated.overlay.allow_skip = form.overlay_allow_skip;
  updated.overlay.allow_snooze = form.overlay_allow_snooze;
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
  updated.start_minimized = form.start_minimized;
  updated.auto_start = form.auto_start;
  updated.statistics.enabled = form.statistics_enabled;
  updated.sound.enabled = form.sound_enabled;
  // A sound this version does not know is shown as the default, and kept until another is chosen.
  const BreakSound* const sound = BreakSoundAt(form.sound_index);
  if (sound != nullptr && form.sound_index != BreakSoundIndex(current.sound.break_end))
  {
    updated.sound.break_end = sound->id;
  }

  if (!errors.empty())
  {
    return std::unexpected(std::move(errors));
  }
  return updated;
}

}  // namespace blinkbreak
