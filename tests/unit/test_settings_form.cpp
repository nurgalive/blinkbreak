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

/// A valid config with values the settings tab cannot show exactly.
AppConfig MakeOddConfig()
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.interval = 90s;
  config.short_break.duration = 20s;
  config.long_break.interval = 150s;
  config.long_break.duration = 45s;
  config.overlay.snooze_duration = 45s;
  config.overlay.opacity = 0.85f;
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

TEST(SettingsFormTest, ShowsIntervalsInWholeMinutesAndDurationsInSeconds)
{
  AppConfig config = ConfigManager::GetDefault();
  config.short_break.interval = 600s;
  config.short_break.duration = 20s;
  config.long_break.interval = 90s;
  config.overlay.snooze_duration = 8s;
  config.notification.warning_time = 30s;
  config.overlay.opacity = 0.85f;

  const SettingsForm form = MakeSettingsForm(config);

  EXPECT_EQ(form.short_interval_minutes, "10");
  EXPECT_EQ(form.short_duration_seconds, "20");
  EXPECT_EQ(form.long_interval_minutes, "1");
  EXPECT_EQ(form.snooze_duration_minutes, "0");
  EXPECT_EQ(form.notification_warning_seconds, "30");
  EXPECT_TRUE(form.overlay_opaque);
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
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 0.85f);
}

// An interval under a minute shows as "0". That must not block saving other settings.
TEST(SettingsFormTest, SubMinuteIntervalDoesNotBlockOtherChanges)
{
  const AppConfig config = MakeSubMinuteConfig();
  SettingsForm form = MakeSettingsForm(config);
  ASSERT_EQ(form.short_interval_minutes, "0");
  form.notification_respect_dnd = !config.notification.respect_dnd;

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.interval, 8s);
  EXPECT_EQ(applied->long_break.interval, 30s);
  EXPECT_EQ(applied->notification.respect_dnd, !config.notification.respect_dnd);
  EXPECT_TRUE(ConfigManager().Validate(*applied).empty());
}

TEST(SettingsFormTest, EditedFieldsAreConvertedToSeconds)
{
  const AppConfig config = MakeOddConfig();
  SettingsForm form = MakeSettingsForm(config);
  form.short_interval_minutes = "25";
  form.long_duration_seconds = "300";
  form.idle_threshold_minutes = "3";

  const auto applied = ApplySettingsForm(config, form);

  ASSERT_TRUE(applied.has_value());
  EXPECT_EQ(applied->short_break.interval, 1500s);
  EXPECT_EQ(applied->long_break.duration, 300s);
  EXPECT_EQ(applied->idle.threshold, 180s);
  EXPECT_EQ(applied->long_break.interval, 150s);
  EXPECT_EQ(applied->idle.reset_long_threshold, 610s);
}

TEST(SettingsFormTest, OpacityChangesOnlyWhenTheSwitchIsFlipped)
{
  AppConfig config = ConfigManager::GetDefault();
  config.overlay.opacity = 0.85f;

  SettingsForm form = MakeSettingsForm(config);
  form.overlay_opaque = false;
  auto applied = ApplySettingsForm(config, form);
  ASSERT_TRUE(applied.has_value());
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 0.7f);

  config.overlay.opacity = 0.5f;
  form = MakeSettingsForm(config);
  EXPECT_FALSE(form.overlay_opaque);
  applied = ApplySettingsForm(config, form);
  ASSERT_TRUE(applied.has_value());
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 0.5f);

  form.overlay_opaque = true;
  applied = ApplySettingsForm(config, form);
  ASSERT_TRUE(applied.has_value());
  EXPECT_FLOAT_EQ(applied->overlay.opacity, 1.0f);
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
  EXPECT_EQ(applied.error()[0].message, "Must be a positive integer.");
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

}  // namespace
}  // namespace blinkbreak
