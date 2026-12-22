// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file sound_player_win.hpp
/// @brief Plays the WAVE resources of the executable through PlaySoundW.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_SOUND_PLAYER_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_SOUND_PLAYER_WIN_HPP

#include <string_view>

#include "../platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief Plays the WAVE resources that resources/sounds.rc puts into the executable.
/// @details PlaySoundW has no volume. The sound is part of the app's own audio session, so the
/// user can change its volume in the Windows volume mixer.
class SoundPlayerWin : public ISoundPlayer
{
public:
  bool Play(std::string_view id) override;

  /// @brief Whether the executable has a sound with @p id.
  [[nodiscard]] static bool HasSound(std::string_view id);
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_SOUND_PLAYER_WIN_HPP
