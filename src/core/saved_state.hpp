// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file saved_state.hpp
/// @brief What the app remembers over a restart, saved as state.json.

#pragma once

#include <chrono>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace blinkbreak
{

/// @brief What the app was doing, as opposed to its settings and the usage history.
///
/// It has a file of its own: config.json holds only what the user has chosen, and nothing is
/// written to statistics.json while the statistics are turned off.
struct SavedState
{
  /// The end of a timed pause. In seconds, so that no number in the file can overflow the finer
  /// ticks of the system clock.
  std::optional<std::chrono::sys_seconds> pause_until;

  bool operator==(const SavedState&) const = default;  ///< Compares every member.

  /// @brief The state as the JSON text of state.json.
  [[nodiscard]] std::string ToJson() const;

  /// @brief Reads the JSON text of state.json. Unknown fields are ignored, so a newer file loads.
  /// @return The state, or a description of the parse error.
  [[nodiscard]] static std::expected<SavedState, std::string> FromJson(std::string_view json);
};

/// @brief The end of the saved pause, if the app should go on with it at @p now.
/// @return nullopt without a saved pause, when it is over, and when it ends later than any pause
/// the app offers. The clock was wrong then or now, and breaks could stay away for years.
[[nodiscard]] std::optional<std::chrono::sys_seconds> PauseToContinue(
    const SavedState& state, std::chrono::system_clock::time_point now);

/// @brief The state file in the folder of @p config_path.
[[nodiscard]] std::filesystem::path SavedStatePathFor(const std::filesystem::path& config_path);

/// @brief Loads the state from @p path. A missing or unreadable file is an empty state.
[[nodiscard]] SavedState LoadSavedState(const std::filesystem::path& path);

/// @brief Writes @p state to @p path, creating the folder if needed.
/// @return An empty error code on success.
[[nodiscard]] std::error_code WriteSavedState(const std::filesystem::path& path,
                                              const SavedState& state);

}  // namespace blinkbreak
