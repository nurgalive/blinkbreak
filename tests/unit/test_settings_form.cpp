// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_settings_form.cpp
/// @brief Unit tests for the settings form conversion.

#include <gtest/gtest.h>

#include "core/config_manager.hpp"
#include "core/settings_form.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;

/// A valid config with durations that are not whole minutes, an opacity the dimming slider
/// cannot show exactly, and switches that differ from the defaults.
AppConfig MakeOddConfig()
{
  AppConfig config = ConfigManager::GetDefault();
  config.overlay.allow_skip = false;
  config.start_minimized = true;
  config.short_break.interval = 90s;
  config.short_break.duration = 20s;
  config.long_break.interval = 150s;
  config.long_break.duration = 45s;
  config.overlay.snooze_duration = 45s;
  config.overlay.opacity = 0.853f;
  config.idle.threshold = 100s;
  config.idle.reset_short_threshold = 130s;
  config.idle.reset_long_threshold = 610s;
  return config;
}

/// A config like the short-interval ones used for manual tests.
AppConfig MakeSubMinuteConfig()
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.interval = 8s;
  config.short_break.duration = 4s;
  config.long_break.interval = 30s;
  config.long_break.duration = 10s;
  return config;
}

TEST(SettingsFormTest, ShowsWholeMinutesAsANumberAndSecondFieldsInSeconds)
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.interval = 600s;
  config.short_break.duration = 20s;
  config.long_break.duration = 300s;
  config.notification.warning_time = 30s;
  config.overlay.opacity = 0.7f;

  const SettingsForm form = MakeSettingsForm(config);

  EXPECT_EQ(form.short_interval_minutes, "10");
  EXPECT_EQ(form.short_duration_seconds, "20");
  EXPECT_EQ(form.long_duration_minutes, "5");
  EXPECT_EQ(form.notification_warning_seconds, "30");
  EXPECT_EQ(form.overlay_dimming_percent, 70);
}

// A minute field must not round: an 8 s interval used to show as "0 minutes".
TEST(SettingsFormTest, ShowsOtherMinuteValuesAsMinutesAndSeconds)
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.interval = 8s;
  config.long_break.interval = 90s;
  config.long_break.duration = 75s;
  config.overlay.snooze_duration = 45s;
  config.idle.threshold = 3601s;

  const SettingsForm form = MakeSettingsForm(config);

  EXPECT_EQ(form.short_interval_minutes, "0:08");
  EXPECT_EQ(form.long_interval_minutes, "1:30");
  EXPECT_EQ(form.long_duration_minutes, "1:15");
  EXPECT_EQ(form.snooze_duration_minutes, "0:45");
  EXPECT_EQ(form.idle_threshold_minutes, "60:01");
}

TEST(SettingsFormTest, MinuteFieldsAcceptMinutesAndSeconds)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.short_interval_minutes = "0:08";
  form.long_interval_minutes = "90:30";
  form.long_duration_minutes = "2:30";
  form.snooze_duration_minutes = "00:45";
  form.idle_threshold_minutes = "2:00";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.interval, 8s);
  EXPECT_EQ(applied->long_break.interval, 5430s);
  EXPECT_EQ(applied->long_break.duration, 150s);
  EXPECT_EQ(applied->overlay.snooze_duration, 45s);
  EXPECT_EQ(applied->idle.threshold, 120s);
}

TEST(SettingsFormTest, MinuteFieldsRejectMalformedMinutesAndSeconds)
{
  const AppConfig config = ConfigManager::GetDefault();

  for (const char* text : {"0:00", "1:5", "1:60", "1:005", ":30", "1:", "-1:30", "1:-5", "+1:30",
                           "1:30:00", " 1:30", "1:30 ", "1.5", "99999999999:00"})
  {
    SettingsForm form = MakeSettingsForm(config);
    form.short_interval_minutes = text;

    const auto applied = ApplySettingsForm(config, form);

    ASSERT_FALSE(applied.has_value()) << text;
    ASSERT_EQ(applied.error().size(), 1u) << text;
    EXPECT_EQ(applied.error()[0].field, "short_break.interval") << text;
    EXPECT_EQ(applied.error()[0].message, "Must be minutes (10) or minutes:seconds (1:30).")
        << text;
  }
}

TEST(SettingsFormTest, SecondFieldsRejectMinutesAndSeconds)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.short_duration_seconds = "0:30";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_FALSE(applied.has_value());
  EXPECT_EQ(applied.error()[0].field, "short_break.duration");
  EXPECT_EQ(applied.error()[0].message, "Must be a positive integer.");
}

// Every value the form shows reads back as the same value when it is entered as an edit.
TEST(SettingsFormTest, EnteringTheShownTextGivesTheSameDuration)
{
  for (const AppConfig& source : {MakeOddConfig(), MakeSubMinuteConfig()})
  {
    const AppConfig current = ConfigManager::GetDefault();

    const auto applied = ApplySettingsForm(current, MakeSettingsForm(source));

    ASSERT_TRUE(applied.has_value());
    EXPECT_EQ(applied->short_break.interval, source.short_break.interval);
    EXPECT_EQ(applied->short_break.duration, source.short_break.duration);
    EXPECT_EQ(applied->long_break.interval, source.long_break.interval);
    EXPECT_EQ(applied->long_break.duration, source.long_break.duration);
    EXPECT_EQ(applied->overlay.snooze_duration, source.overlay.snooze_duration);
    EXPECT_EQ(applied->idle.threshold, source.idle.threshold);
    EXPECT_EQ(applied->idle.reset_short_threshold, source.idle.reset_short_threshold);
    EXPECT_EQ(applied->idle.reset_long_threshold, source.idle.reset_long_threshold);
  }
}

TEST(SettingsFormTest, UntouchedFormKeepsConfigExactly)
{
  for (const AppConfig& config :
       {ConfigManager::GetDefault(), MakeOddConfig(), MakeSubMinuteConfig()})
  {
    ASSERT_TRUE(ConfigManager().Validate(config).empty());

    const auto applied = ApplySettingsForm(config, MakeSettingsForm(config));

    ASSERT_TRUE(applied.has_value());
    EXPECT_EQ(*applied, config);
  }
}

TEST(SettingsFormTest, ChangingOneSettingKeepsValuesTheFormRounds)
{
  const AppConfig config = MakeOddConfig();
  SettingsForm form = MakeSettingsForm(config);
  form.theme_follow_system = false;
  form.theme_dark_mode = true;

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  AppConfig expected = config;
  expected.theme.follow_system = false;
  expected.theme.dark_mode = true;
  EXPECT_EQ(*applied, expected);
  EXPECT_EQ(applied->short_break.interval, 90s);
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 0.853f);
}

// An interval under a minute must not block saving other settings.
TEST(SettingsFormTest, SubMinuteIntervalDoesNotBlockOtherChanges)
{
  const AppConfig config = MakeSubMinuteConfig();
  SettingsForm form = MakeSettingsForm(config);
  ASSERT_EQ(form.short_interval_minutes, "0:08");
  form.notification_respect_dnd = !config.notification.respect_dnd;

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.interval, 8s);
  EXPECT_EQ(applied->long_break.interval, 30s);
  EXPECT_EQ(applied->notification.respect_dnd, !config.notification.respect_dnd);
  EXPECT_TRUE(ConfigManager().Validate(*applied).empty());
}

/// Minutes are multiplied in Duration's 64-bit count, so the largest accepted number of minutes
/// gives more seconds than an int holds without wrapping.
TEST(SettingsFormTest, LargestMinuteValuesDoNotOverflow)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.long_interval_minutes = "2147483647";
  form.snooze_duration_minutes = "2147483647:59";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->long_break.interval, Duration(2147483647LL * 60));
  EXPECT_EQ(applied->overlay.snooze_duration, Duration(2147483647LL * 60 + 59));
}

TEST(SettingsFormTest, EditedFieldsAreConvertedToSeconds)
{
  const AppConfig config = MakeOddConfig();
  SettingsForm form = MakeSettingsForm(config);
  form.short_interval_minutes = "25";
  form.long_duration_minutes = "5";
  form.idle_threshold_minutes = "3";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.interval, 1500s);
  EXPECT_EQ(applied->long_break.duration, 300s);
  EXPECT_EQ(applied->idle.threshold, 180s);
  EXPECT_EQ(applied->long_break.interval, 150s);
  EXPECT_EQ(applied->idle.reset_long_threshold, 610s);
}

TEST(SettingsFormTest, ShowsAndAppliesTheBreakTypeActionAndStartupSwitches)
{
  AppConfig config = ConfigManager::GetDefault();
  config.long_break.enabled = false;
  config.overlay.allow_snooze = false;
  config.start_minimized = true;
  config.auto_start = false;

  SettingsForm form = MakeSettingsForm(config);
  EXPECT_TRUE(form.short_enabled);
  EXPECT_FALSE(form.long_enabled);
  EXPECT_TRUE(form.overlay_allow_skip);
  EXPECT_FALSE(form.overlay_allow_snooze);
  EXPECT_TRUE(form.start_minimized);
  EXPECT_FALSE(form.auto_start);

  form.short_enabled = false;
  form.long_enabled = true;
  form.overlay_allow_skip = false;
  form.overlay_allow_snooze = true;
  form.start_minimized = false;
  form.auto_start = true;
  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_FALSE(applied->short_break.enabled);
  EXPECT_TRUE(applied->long_break.enabled);
  EXPECT_FALSE(applied->overlay.allow_skip);
  EXPECT_TRUE(applied->overlay.allow_snooze);
  EXPECT_FALSE(applied->start_minimized);
  EXPECT_TRUE(applied->auto_start);
}

TEST(SettingsFormTest, DimmingShowsTheOpacityAsAWholePercentage)
{
  AppConfig config = ConfigManager::GetDefault();
  config.overlay.opacity = 0.853f;

  EXPECT_EQ(MakeSettingsForm(config).overlay_dimming_percent, 85);
}

TEST(SettingsFormTest, OpacityChangesOnlyWhenTheDimmingIsMoved)
{
  AppConfig config = ConfigManager::GetDefault();
  config.overlay.opacity = 0.853f;
  SettingsForm form = MakeSettingsForm(config);

  auto applied = ApplySettingsForm(config, form);
  ASSERT_TRUE(applied.has_value());
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 0.853f) << "the slider shows 85%, but nobody moved it";

  form.overlay_dimming_percent = 40;
  applied = ApplySettingsForm(config, form);
  ASSERT_TRUE(applied.has_value());
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 0.4f);

  form.overlay_dimming_percent = 100;
  applied = ApplySettingsForm(config, form);
  ASSERT_TRUE(applied.has_value());
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 1.0f);
}

TEST(SettingsFormTest, DimmingOutsideZeroToHundredIsRejected)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.overlay_dimming_percent = 101;

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_FALSE(applied.has_value());
  ASSERT_EQ(applied.error().size(), 1u);
  EXPECT_EQ(applied.error()[0].field, "overlay.opacity");
}

TEST(SettingsFormTest, ReportsEveryInvalidNumberField)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.short_interval_minutes = "abc";
  form.snooze_duration_minutes = "";
  form.idle_reset_long_threshold_minutes = "-5";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_FALSE(applied.has_value());
  ASSERT_EQ(applied.error().size(), 3u);
  EXPECT_EQ(applied.error()[0].field, "short_break.interval");
  EXPECT_EQ(applied.error()[1].field, "overlay.snooze_duration");
  EXPECT_EQ(applied.error()[2].field, "idle.reset_long_threshold");
  EXPECT_EQ(applied.error()[0].message, "Must be minutes (10) or minutes:seconds (1:30).");
}

TEST(SettingsFormTest, EnteredZeroIsRejected)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.short_interval_minutes = "0";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_FALSE(applied.has_value());
  EXPECT_EQ(applied.error()[0].field, "short_break.interval");
}

TEST(SettingsFormTest, EnteredWarningTimeMustBeFiveToThreeHundredSeconds)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);

  for (const char* text : {"4", "301"})
  {
    form.notification_warning_seconds = text;
    const auto applied = ApplySettingsForm(config, form);
    ASSERT_FALSE(applied.has_value()) << text;
    EXPECT_EQ(applied.error()[0].field, "notification.warning_time") << text;
  }

  for (const char* text : {"5", "300"})
  {
    form.notification_warning_seconds = text;
    EXPECT_TRUE(ApplySettingsForm(config, form).has_value()) << text;
  }
}

TEST(SettingsFormTest, WarningTimeFromConfigFileIsNotRangeChecked)
{
  AppConfig config = ConfigManager::GetDefault();
  config.notification.warning_time = 400s;
  SettingsForm form = MakeSettingsForm(config);
  form.idle_show_timer = !config.idle.show_timer;

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->notification.warning_time, 400s);
}

// --- Messages, sound, pause and statistics ---

TEST(SettingsFormTest, ShowsOneMessageOnEachLine)
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.messages = {"First", "Second"};

  EXPECT_EQ(MakeSettingsForm(config).short_messages, "First\nSecond");
}

TEST(SettingsFormTest, ReadsTheMessagesWithoutEmptyLinesAndOuterSpaces)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.short_messages = "\n  Look out of the window \r\n\n\tDrink some water\n   \n";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.messages,
            (std::vector<std::string>{"Look out of the window", "Drink some water"}));
  EXPECT_EQ(applied->long_break.messages, config.long_break.messages);
}

TEST(SettingsFormTest, RejectsMessagesWithoutAnyText)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.long_messages = " \n\n";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_FALSE(applied.has_value());
  ASSERT_EQ(applied.error().size(), 1U);
  EXPECT_EQ(applied.error()[0].field, "long_break.messages");
}

// The limit counts characters, not the bytes of their UTF-8 form.
TEST(SettingsFormTest, MessageCanHaveTwoHundredCharacters)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  std::string longest;
  for (int i = 0; i < 200; ++i)
  {
    longest += "\xD0\xB6";  // One Cyrillic letter.
  }

  form.short_messages = longest;
  EXPECT_TRUE(ApplySettingsForm(config, form).has_value());

  form.short_messages = longest + "!";
  const auto applied = ApplySettingsForm(config, form);
  ASSERT_FALSE(applied.has_value());
  EXPECT_EQ(applied.error()[0].field, "short_break.messages");
}

// Written by hand in config.json. The text box shows it as two lines.
TEST(SettingsFormTest, MessageWithALineBreakSurvivesOtherChanges)
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.messages = {"Two\nlines", "One line"};
  SettingsForm form = MakeSettingsForm(config);
  form.auto_start = !form.auto_start;

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.messages, config.short_break.messages);
}

TEST(SettingsFormTest, ShowsAndAppliesTheSoundPauseAndStatisticsSettings)
{
  AppConfig config = ConfigManager::GetDefault();
  config.sound.break_end = "bell";
  SettingsForm form = MakeSettingsForm(config);
  EXPECT_FALSE(form.sound_enabled);
  EXPECT_EQ(form.sound_index, 1);
  EXPECT_EQ(form.tomorrow_starts_at, "06:00");
  EXPECT_TRUE(form.statistics_enabled);

  form.sound_enabled = true;
  form.sound_index = 3;
  form.tomorrow_starts_at = "5:30";
  form.statistics_enabled = false;
  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_TRUE(applied->sound.enabled);
  EXPECT_EQ(applied->sound.break_end, "bowl");
  EXPECT_EQ(applied->pause.tomorrow_starts_at, "05:30");
  EXPECT_FALSE(applied->statistics.enabled);
}

TEST(SettingsFormTest, RejectsATimeThatIsNoTimeOfDay)
{
  const AppConfig config = ConfigManager::GetDefault();
  SettingsForm form = MakeSettingsForm(config);
  form.tomorrow_starts_at = "morning";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_FALSE(applied.has_value());
  EXPECT_EQ(applied.error()[0].field, "pause.tomorrow_starts_at");
}

TEST(SettingsFormTest, UnknownSoundIsKeptUntilAnotherOneIsChosen)
{
  AppConfig config = ConfigManager::GetDefault();
  config.sound.break_end = "from-a-newer-version";
  SettingsForm form = MakeSettingsForm(config);
  EXPECT_EQ(form.sound_index, 0);

  form.auto_start = !form.auto_start;
  EXPECT_EQ(ApplySettingsForm(config, form)->sound.break_end, "from-a-newer-version");

  form.sound_index = 2;
  EXPECT_EQ(ApplySettingsForm(config, form)->sound.break_end, "marimba");
}

}  // namespace
}  // namespace blinkbreak
