// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file sound_player_win.cpp
/// @brief Plays the WAVE resources of the executable through PlaySoundW.

#include "sound_player_win.hpp"

// clang-format off: mmsystem.h needs the types windows.h declares.
#ifndef NOMINMAX
  #define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
// clang-format on

#include <memory>
#include <string>

#include <spdlog/spdlog.h>

namespace blinkbreak::platform
{
namespace
{

/// The ids are plain ASCII names.
std::wstring ResourceName(std::string_view id)
{
  return {id.begin(), id.end()};
}

}  // namespace

bool SoundPlayerWin::HasSound(std::string_view id)
{
  return !id.empty() &&
         FindResourceW(GetModuleHandleW(nullptr), ResourceName(id).c_str(), L"WAVE") != nullptr;
}

bool SoundPlayerWin::Play(std::string_view id)
{
  if (!HasSound(id))
  {
    spdlog::warn("There is no sound '{}'", id);
    return false;
  }

  // Without SND_NODEFAULT, Windows would play its own default sound when this one fails.
  if (PlaySoundW(ResourceName(id).c_str(), GetModuleHandleW(nullptr),
                 SND_RESOURCE | SND_ASYNC | SND_NODEFAULT) == FALSE)
  {
    // For example on a PC without an audio device.
    spdlog::warn("Could not play the sound '{}'", id);
    return false;
  }
  spdlog::debug("Playing the sound '{}'", id);
  return true;
}

std::unique_ptr<ISoundPlayer> CreateSoundPlayer()
{
  return std::make_unique<SoundPlayerWin>();
}

}  // namespace blinkbreak::platform
