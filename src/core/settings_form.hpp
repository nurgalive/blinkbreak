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
/// The messages of a break type are one text with a message on each line.
struct SettingsForm
{
  bool short_enabled = true;
  std::string short_interval_minutes;
  std::string short_duration_seconds;
  std::string short_messages;
  bool long_enabled = true;
  std::string long_interval_minutes;
  std::string long_duration_minutes;
  std::string long_messages;
  std::string snooze_duration_minutes;
  bool overlay_all_monitors = true;
  int overlay_dimming_percent = 70;
  bool overlay_allow_skip = true;
  bool overlay_allow_snooze = true;
  bool sound_enabled = false;
  int sound_index = 0;  ///< The position in kBreakSounds.
  bool theme_follow_system = true;
  bool theme_dark_mode = false;
  bool notification_enabled = true;
  std::string notification_warning_seconds;
  bool notification_respect_dnd = true;
  bool notification_respect_fullscreen = false;
  bool idle_enabled = true;
  std::string idle_threshold_minutes;
  bool idle_pause_on_idle = true;
  bool idle_show_timer = false;
  bool idle_reset_short_on_idle = true;
  std::string idle_reset_short_threshold_minutes;
  bool idle_reset_long_on_idle = true;
  std::string idle_reset_long_threshold_minutes;
  bool start_minimized = false;
  bool auto_start = true;
  std::string tomorrow_starts_at;
  bool statistics_enabled = true;
};

/// @brief Builds the settings form that shows @p config.
[[nodiscard]] SettingsForm MakeSettingsForm(const AppConfig& config);

/// @brief The messages of a break as the settings tab shows them: one on each line.
[[nodiscard]] std::string MessagesText(const std::vector<std::string>& messages);

/// @brief Applies the settings form to @p current.
/// @details A field that still shows what MakeSettingsForm(current) shows keeps the value from
/// @p current. Values the form cannot show exactly, such as an opacity of 0.853, therefore survive
/// saving another setting. Only changed fields are parsed and range-checked. Minute fields accept
/// whole minutes or minutes:seconds. In the messages, spaces around a line and empty lines are
/// dropped. The result is not checked with ConfigManager::Validate.
/// @return The updated config, or one error per invalid field. ConfigError::field names the
/// config field, for example "short_break.interval", as ConfigManager::Validate does.
[[nodiscard]] std::expected<AppConfig, std::vector<ConfigError>> ApplySettingsForm(
    const AppConfig& current, const SettingsForm& form);

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_SETTINGS_FORM_HPP
