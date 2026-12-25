// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file settings_form.hpp
/// @brief Conversion between AppConfig and the values shown in the settings tab.

#ifndef BLINKBREAK_CORE_SETTINGS_FORM_HPP
#define BLINKBREAK_CORE_SETTINGS_FORM_HPP

#include <expected>
#include <string>
#include <vector>

#include "config_manager.hpp"
#include "config_types.hpp"

namespace blinkbreak
{

/// @brief The values shown in the settings tab.
/// @details Number fields hold the text the user sees. Intervals, the long-break duration, the
/// snooze duration and the idle thresholds are shown in minutes: whole minutes as a number ("10"),
/// anything else as minutes:seconds ("0:08", "1:30"). The short-break duration and the warning
/// time are shown in seconds. The overlay opacity is shown as a whole percentage, the dimming.
/// The messages are not part of it: the settings tab saves each change to them at once, with the
/// functions in message_list.hpp.
struct SettingsForm
{
  bool short_enabled = true;                       ///< Whether short breaks are on.
  std::string short_interval_minutes;              ///< Time between short breaks.
  std::string short_duration_seconds;              ///< Length of a short break.
  bool long_enabled = true;                        ///< Whether long breaks are on.
  std::string long_interval_minutes;               ///< Time between long breaks.
  std::string long_duration_minutes;               ///< Length of a long break.
  std::string snooze_duration_minutes;             ///< How long Snooze puts a break off.
  bool overlay_all_monitors = true;                ///< Show the break screen on every monitor.
  int overlay_dimming_percent = 70;                ///< How dark the break screen is.
  bool overlay_allow_skip = true;                  ///< Offer Skip.
  bool overlay_allow_snooze = true;                ///< Offer Snooze.
  bool sound_enabled = false;                      ///< Play a sound when a break ends.
  int sound_index = 0;                             ///< The position in kBreakSounds.
  bool theme_follow_system = true;                 ///< Use the light or dark mode of Windows.
  bool theme_dark_mode = false;                    ///< Dark mode, if Windows does not decide.
  bool notification_enabled = true;                ///< Show a toast before a break.
  std::string notification_warning_seconds;        ///< How long before the break.
  bool notification_respect_dnd = true;            ///< No breaks during Do Not Disturb.
  bool notification_respect_fullscreen = false;    ///< No breaks during full-screen apps.
  bool notification_hold_during_calls = true;      ///< Hold breaks back during a call.
  bool idle_enabled = true;                        ///< Detect idle time.
  std::string idle_threshold_minutes;              ///< Time without input that counts as idle.
  bool idle_pause_on_idle = true;                  ///< Pause the timers while idle.
  bool idle_show_timer = false;                    ///< Show the idle time.
  bool idle_reset_short_on_idle = true;            ///< Count idle time as a short break.
  std::string idle_reset_short_threshold_minutes;  ///< How much idle time.
  bool idle_reset_long_on_idle = true;             ///< Count idle time as a long break.
  std::string idle_reset_long_threshold_minutes;   ///< How much idle time.
  bool start_minimized = false;                    ///< Start in the tray, without the window.
  bool auto_start = true;                          ///< Start the timers with the app.
  std::string tomorrow_starts_at;                  ///< When a pause until tomorrow ends, "HH:MM".
  bool statistics_enabled = true;                  ///< Record breaks and screen time.
};

/// @brief Builds the settings form that shows @p config.
[[nodiscard]] SettingsForm MakeSettingsForm(const AppConfig& config);

/// @brief Applies the settings form to @p current.
/// @details A field that still shows what MakeSettingsForm(current) shows keeps the value from
/// @p current. Values the form cannot show exactly, such as an opacity of 0.853, therefore survive
/// saving another setting. Only changed fields are parsed and range-checked. Minute fields accept
/// whole minutes or minutes:seconds. The result is not checked with ConfigManager::Validate.
/// @return The updated config, or one error per invalid field. ConfigError::field names the
/// config field, for example "short_break.interval", as ConfigManager::Validate does.
[[nodiscard]] std::expected<AppConfig, std::vector<ConfigError>> ApplySettingsForm(
    const AppConfig& current, const SettingsForm& form);

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_SETTINGS_FORM_HPP
