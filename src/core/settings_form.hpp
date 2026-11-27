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
/// @details Number fields hold the text the user sees. Intervals, the snooze duration and the
/// idle thresholds are shown in whole minutes; break durations and the warning time in seconds.
/// The overlay opacity is shown as an "opaque" switch.
struct SettingsForm
{
  std::string short_interval_minutes;
  std::string short_duration_seconds;
  std::string long_interval_minutes;
  std::string long_duration_seconds;
  std::string snooze_duration_minutes;
  bool overlay_all_monitors = true;
  bool overlay_opaque = false;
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
};

/// @brief Builds the settings form that shows @p config.
[[nodiscard]] SettingsForm MakeSettingsForm(const AppConfig& config);

/// @brief Applies the settings form to @p current.
/// @details A field that still shows what MakeSettingsForm(current) shows keeps the value from
/// @p current. Values the form cannot show exactly, such as an interval of 90 s or an opacity of
/// 0.85, therefore survive saving another setting. Only changed fields are parsed and
/// range-checked. The result is not checked with ConfigManager::Validate.
/// @return The updated config, or one error per invalid field. ConfigError::field names the
/// config field, for example "short_break.interval", as ConfigManager::Validate does.
[[nodiscard]] std::expected<AppConfig, std::vector<ConfigError>> ApplySettingsForm(
    const AppConfig& current, const SettingsForm& form);

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_SETTINGS_FORM_HPP
