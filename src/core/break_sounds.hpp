// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file break_sounds.hpp
/// @brief The sounds a break can end with.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

namespace blinkbreak
{

/// @brief One of the built-in sounds.
struct BreakSound
{
  std::string_view id;    ///< The name in config.json and in resources/sounds.rc.
  std::string_view name;  ///< The name in the settings tab.
};

/// @brief The built-in sounds, in the order the settings tab shows them. The first is the default.
inline constexpr std::array<BreakSound, 5> kBreakSounds{{
    {.id = "chime", .name = "Chime"},
    {.id = "bell", .name = "Bell"},
    {.id = "marimba", .name = "Marimba"},
    {.id = "bowl", .name = "Bowl"},
    {.id = "harp", .name = "Harp"},
}};

/// @brief The position of the sound with @p id in kBreakSounds.
/// @details An unknown id gives the default, so a config from another version still plays a sound.
[[nodiscard]] constexpr int BreakSoundIndex(std::string_view id)
{
  const auto found = std::ranges::find(kBreakSounds, id, &BreakSound::id);
  return found == kBreakSounds.end()
             ? 0
             : static_cast<int>(std::ranges::distance(kBreakSounds.begin(), found));
}

/// @brief The sound at @p index in kBreakSounds, or null when there is none.
[[nodiscard]] constexpr const BreakSound* BreakSoundAt(int index)
{
  return std::cmp_greater_equal(index, 0) && std::cmp_less(index, kBreakSounds.size())
             ? &kBreakSounds.at(static_cast<std::size_t>(index))
             : nullptr;
}

}  // namespace blinkbreak
