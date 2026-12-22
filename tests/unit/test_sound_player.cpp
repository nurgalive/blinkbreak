// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_sound_player.cpp
/// @brief Unit tests for the built-in sounds. No test plays one.

#include <gtest/gtest.h>

#include "core/break_sounds.hpp"
#include "core/config_manager.hpp"
#include "platform/windows/sound_player_win.hpp"

namespace blinkbreak::platform
{
namespace
{

/// @test Every sound the settings tab offers is in resources/sounds.rc.
TEST(SoundPlayerTest, EverySoundIsInTheExecutable)
{
  for (const BreakSound& sound : kBreakSounds)
  {
    EXPECT_TRUE(SoundPlayerWin::HasSound(sound.id)) << sound.id;
  }
}

/// @test An unknown sound is refused, instead of playing the Windows default sound.
TEST(SoundPlayerTest, UnknownSoundIsRefused)
{
  EXPECT_FALSE(SoundPlayerWin::HasSound(""));
  EXPECT_FALSE(CreateSoundPlayer()->Play("no-such-sound"));
}

TEST(BreakSoundsTest, IndexFindsTheSoundAndFallsBackToTheDefault)
{
  EXPECT_EQ(BreakSoundIndex("chime"), 0);
  EXPECT_EQ(BreakSoundIndex("harp"), 4);
  EXPECT_EQ(BreakSoundIndex("from-a-newer-version"), 0);
  EXPECT_EQ(ConfigManager::GetDefault().sound.break_end, kBreakSounds[0].id);
}

TEST(BreakSoundsTest, ThereIsNoSoundOutsideTheList)
{
  ASSERT_NE(BreakSoundAt(4), nullptr);
  EXPECT_EQ(BreakSoundAt(4)->id, "harp");
  EXPECT_EQ(BreakSoundAt(5), nullptr);
  EXPECT_EQ(BreakSoundAt(-1), nullptr);
}

}  // namespace
}  // namespace blinkbreak::platform
