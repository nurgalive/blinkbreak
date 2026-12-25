// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file config_types.hpp
/// @brief Configuration data structures.

#pragma once

#include <string>
#include <vector>

#include <blinkbreak/types.hpp>
#include <glaze/glaze.hpp>

namespace blinkbreak
{

/// @brief Configuration for a break type (short or long).
struct BreakConfig
{
  bool enabled = true;                   ///< Whether this break type is enabled.
  Duration interval = Duration::zero();  ///< Time between breaks.
  Duration duration = Duration::zero();  ///< Break duration.
  std::vector<std::string> messages;     ///< Messages to display during break.
  bool rotate_messages = true;           ///< Whether to rotate through messages.

  bool operator==(const BreakConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for idle detection.
struct IdleConfig
{
  bool enabled = true;                    ///< Whether idle detection is enabled.
  Duration threshold = Duration::zero();  ///< Time before considered idle.
  bool pause_on_idle = true;              ///< Pause timer when idle.
  bool show_timer = false;                ///< Show idle timer in UI.

  /// @brief Reset short break on idle settings.
  /// When enabled, after the user is idle for reset_short_threshold duration,
  /// the short break timer will be reset (as if the short break was taken).
  bool reset_short_on_idle = true;                  ///< Enable short-break reset after idle.
  Duration reset_short_threshold = Duration(1200);  ///< 20 minutes default.

  /// @brief Reset long break on idle settings.
  /// When enabled, after the user is idle for reset_long_threshold duration,
  /// the long break timer will be reset (as if the long break was taken).
  bool reset_long_on_idle = true;                  ///< Enable long-break reset after idle.
  Duration reset_long_threshold = Duration(1200);  ///< 20 minutes default.

  bool operator==(const IdleConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for notifications.
struct NotificationConfig
{
  bool enabled = true;                   ///< Whether notifications are enabled.
  Duration warning_time = Duration(30);  ///< Time before break to show warning.
  bool respect_dnd = true;               ///< Respect Do Not Disturb mode.
  bool respect_fullscreen = false;       ///< Respect full-screen app detection (QUNS_BUSY).
  bool hold_during_calls = true;         ///< Hold breaks back until a call is over.
  /// Apps that can use the microphone and camera without being a call; see app_id.hpp.
  std::vector<std::string> calls_ignored_apps;

  bool operator==(const NotificationConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for the break overlay.
struct OverlayConfig
{
  float opacity = 0.7f;                      ///< Overlay opacity (0.0 - 1.0).
  bool show_on_all_monitors = true;          ///< Show overlay on all monitors.
  bool allow_skip = true;                    ///< Allow skipping breaks.
  bool allow_snooze = true;                  ///< Allow snoozing breaks.
  Duration snooze_duration = Duration(300);  ///< Default snooze duration.

  bool operator==(const OverlayConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for application theming.
struct ThemeConfig
{
  bool follow_system = true;  ///< Follow the operating system theme.
  bool dark_mode = false;     ///< Use dark mode when not following the system.

  bool operator==(const ThemeConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for the sound at the end of a break.
struct SoundConfig
{
  bool enabled = false;             ///< Play a sound when a break ends.
  std::string break_end = "chime";  ///< The sound's id; see break_sounds.hpp.

  bool operator==(const SoundConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for pauses that end on their own.
struct PauseConfig
{
  std::string tomorrow_starts_at = "06:00";  ///< When "Pause until tomorrow" ends, local time.

  bool operator==(const PauseConfig&) const = default;  ///< Compares every member.
};

/// @brief Configuration for the usage history.
struct StatisticsConfig
{
  bool enabled = true;  ///< Record breaks and screen time in statistics.json.

  bool operator==(const StatisticsConfig&) const = default;  ///< Compares every member.
};

/// @brief Complete application configuration.
struct AppConfig
{
  BreakConfig short_break;          ///< Short break configuration.
  BreakConfig long_break;           ///< Long break configuration.
  IdleConfig idle;                  ///< Idle detection configuration.
  NotificationConfig notification;  ///< Notification configuration.
  OverlayConfig overlay;            ///< Overlay configuration.
  ThemeConfig theme;                ///< Application theme configuration.
  SoundConfig sound;                ///< Break end sound configuration.
  PauseConfig pause;                ///< Timed pause configuration.
  StatisticsConfig statistics;      ///< Usage history configuration.
  bool start_minimized = false;     ///< Start in system tray.
  bool auto_start = true;           ///< Auto-start timer on launch.

  bool operator==(const AppConfig&) const = default;  ///< Compares every member.
};

}  // namespace blinkbreak

/// @cond GLAZE_METADATA (the names of the settings in config.json)

template <>
struct glz::meta<blinkbreak::BreakConfig>
{
  using T = blinkbreak::BreakConfig;
  static constexpr auto value =
      glz::object("enabled", &T::enabled, "interval_seconds", &T::interval, "duration_seconds",
                  &T::duration, "messages", &T::messages, "rotate_messages", &T::rotate_messages);
};

template <>
struct glz::meta<blinkbreak::IdleConfig>
{
  using T = blinkbreak::IdleConfig;
  static constexpr auto value =
      glz::object("enabled", &T::enabled, "threshold_seconds", &T::threshold, "pause_on_idle",
                  &T::pause_on_idle, "show_timer", &T::show_timer, "reset_short_on_idle",
                  &T::reset_short_on_idle, "reset_short_threshold_seconds",
                  &T::reset_short_threshold, "reset_long_on_idle", &T::reset_long_on_idle,
                  "reset_long_threshold_seconds", &T::reset_long_threshold);
};

template <>
struct glz::meta<blinkbreak::NotificationConfig>
{
  using T = blinkbreak::NotificationConfig;
  static constexpr auto value = glz::object(
      "enabled", &T::enabled, "warning_seconds", &T::warning_time, "respect_dnd", &T::respect_dnd,
      "respect_fullscreen", &T::respect_fullscreen, "hold_during_calls", &T::hold_during_calls,
      "calls_ignored_apps", &T::calls_ignored_apps);
};

template <>
struct glz::meta<blinkbreak::OverlayConfig>
{
  using T = blinkbreak::OverlayConfig;
  static constexpr auto value =
      glz::object("opacity", &T::opacity, "show_on_all_monitors", &T::show_on_all_monitors,
                  "allow_skip", &T::allow_skip, "allow_snooze", &T::allow_snooze,
                  "snooze_duration_seconds", &T::snooze_duration);
};

template <>
struct glz::meta<blinkbreak::ThemeConfig>
{
  using T = blinkbreak::ThemeConfig;
  static constexpr auto value =
      glz::object("follow_system", &T::follow_system, "dark_mode", &T::dark_mode);
};

template <>
struct glz::meta<blinkbreak::SoundConfig>
{
  using T = blinkbreak::SoundConfig;
  static constexpr auto value = glz::object("enabled", &T::enabled, "break_end", &T::break_end);
};

template <>
struct glz::meta<blinkbreak::PauseConfig>
{
  using T = blinkbreak::PauseConfig;
  static constexpr auto value = glz::object("tomorrow_starts_at", &T::tomorrow_starts_at);
};

template <>
struct glz::meta<blinkbreak::StatisticsConfig>
{
  using T = blinkbreak::StatisticsConfig;
  static constexpr auto value = glz::object("enabled", &T::enabled);
};

template <>
struct glz::meta<blinkbreak::AppConfig>
{
  using T = blinkbreak::AppConfig;
  static constexpr auto value =
      glz::object("short_break", &T::short_break, "long_break", &T::long_break, "idle", &T::idle,
                  "notification", &T::notification, "overlay", &T::overlay, "theme", &T::theme,
                  "sound", &T::sound, "pause", &T::pause, "statistics", &T::statistics,
                  "start_minimized", &T::start_minimized, "auto_start", &T::auto_start);
};

/// @endcond
