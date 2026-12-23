// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_config_manager.cpp
/// @brief Unit tests for the ConfigManager class.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "core/config_manager.hpp"
#include "temp_dir.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;

/// @brief Test fixture for ConfigManager tests.
class ConfigManagerTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    config_manager_ = std::make_unique<ConfigManager>();
    test_dir_ = test::MakeTestDir("config");
  }

  void TearDown() override { test::RemoveTestDir(test_dir_); }

  /// @brief Creates a test config file with given content.
  std::filesystem::path CreateTestFile(const std::string& content,
                                       const std::string& filename = "test_config.json")
  {
    auto path = test_dir_ / filename;
    std::ofstream file(path);
    file << content;
    return path;
  }

  std::unique_ptr<ConfigManager> config_manager_;
  std::filesystem::path test_dir_;
};

// ============================================================================
// Default Configuration Tests
// ============================================================================

/// @test GetDefault returns valid configuration.
TEST_F(ConfigManagerTest, GetDefaultReturnsValidConfig)
{
  auto config = ConfigManager::GetDefault();

  EXPECT_TRUE(config.short_break.enabled);
  EXPECT_EQ(config.short_break.interval, 600s);
  EXPECT_EQ(config.short_break.duration, 20s);
  EXPECT_FALSE(config.short_break.messages.empty());

  EXPECT_TRUE(config.long_break.enabled);
  EXPECT_EQ(config.long_break.interval, 3600s);
  EXPECT_EQ(config.long_break.duration, 300s);

  EXPECT_TRUE(config.idle.enabled);
  EXPECT_EQ(config.idle.threshold, 180s);

  EXPECT_TRUE(config.notification.enabled);
  EXPECT_EQ(config.notification.warning_time, 30s);

  EXPECT_TRUE(config.theme.follow_system);
  EXPECT_FALSE(config.theme.dark_mode);

  EXPECT_FLOAT_EQ(config.overlay.opacity, 0.7f);
}

/// @test Notification defaults are correct.
TEST_F(ConfigManagerTest, NotificationConfigDefaults)
{
  auto config = ConfigManager::GetDefault();

  EXPECT_TRUE(config.notification.enabled);
  EXPECT_EQ(config.notification.warning_time, 30s);
  EXPECT_TRUE(config.notification.respect_dnd);
  EXPECT_FALSE(config.notification.respect_fullscreen);
  EXPECT_TRUE(config.notification.hold_during_calls);
  EXPECT_TRUE(config.notification.calls_ignored_apps.empty());
}

/// @test A new install starts its breaks on launch and shows its window.
TEST_F(ConfigManagerTest, StartupDefaults)
{
  auto config = ConfigManager::GetDefault();

  EXPECT_TRUE(config.auto_start);
  EXPECT_FALSE(config.start_minimized);
}

/// @test GetDefault configuration passes validation.
TEST_F(ConfigManagerTest, DefaultConfigPassesValidation)
{
  auto config = ConfigManager::GetDefault();
  auto errors = config_manager_->Validate(config);
  EXPECT_TRUE(errors.empty());
}

/// @test GetDefaultPath returns non-empty path.
TEST_F(ConfigManagerTest, GetDefaultPathReturnsNonEmpty)
{
  auto path = ConfigManager::GetDefaultPath();
  EXPECT_FALSE(path.empty());
  EXPECT_TRUE(path.string().find("config.json") != std::string::npos);
}

// ============================================================================
// JSON Parsing Tests
// ============================================================================

/// @test ParseJson parses valid JSON.
TEST_F(ConfigManagerTest, ParseJsonParsesValidJson)
{
  std::string json = R"({
        "short_break": {
            "enabled": true,
            "interval_seconds": 300,
            "duration_seconds": 15,
            "messages": ["Test message"],
            "rotate_messages": false
        },
        "long_break": {
            "enabled": false,
            "interval_seconds": 1800,
            "duration_seconds": 120,
            "messages": ["Long break"],
            "rotate_messages": true
        }
    })";

  auto result = config_manager_->ParseJson(json);

  ASSERT_TRUE(result.has_value());
  EXPECT_TRUE(result->short_break.enabled);
  EXPECT_EQ(result->short_break.interval, 300s);
  EXPECT_EQ(result->short_break.duration, 15s);
  EXPECT_FALSE(result->short_break.rotate_messages);
  EXPECT_FALSE(result->long_break.enabled);
}

/// @test ParseJson returns error for invalid JSON.
TEST_F(ConfigManagerTest, ParseJsonReturnsErrorForInvalidJson)
{
  std::string invalid_json = "{ invalid json }";

  auto result = config_manager_->ParseJson(invalid_json);

  EXPECT_FALSE(result.has_value());
  EXPECT_FALSE(result.error().message.empty());
}

/// @test ParseJson keeps valid non-ASCII UTF-8 messages intact.
TEST_F(ConfigManagerTest, ParseJsonPreservesUtf8Messages)
{
  // "Größe ✓ 目" as UTF-8 bytes, so the test does not depend on the source
  // file encoding. The literal is split so "\x9F" does not absorb the "e".
  const std::string message =
      "Gr\xC3\xB6\xC3\x9F"
      "e \xE2\x9C\x93 \xE7\x9B\xAE";
  auto config = ConfigManager::GetDefault();
  config.short_break.messages = {message};

  auto parsed = config_manager_->ParseJson(config_manager_->ToJson(config));

  ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
  ASSERT_EQ(parsed->short_break.messages.size(), 1u);
  EXPECT_EQ(parsed->short_break.messages[0], message);
}

/// @test ParseJson rejects strings that are not valid UTF-8.
/// Glaze 8 and later validate UTF-8 on read; Glaze 7 kept the raw bytes.
TEST_F(ConfigManagerTest, ParseJsonRejectsInvalidUtf8)
{
  // 0xE4 is "ä" in Windows-1252 but a lead byte without continuation in UTF-8.
  const std::string json = "{\"short_break\":{\"messages\":[\"K\xE4se\"]}}";

  auto result = config_manager_->ParseJson(json);

  ASSERT_FALSE(result.has_value());
  EXPECT_NE(result.error().message.find("invalid_utf8"), std::string::npos)
      << result.error().message;
}

/// @test ParseJson merges with defaults for missing fields.
TEST_F(ConfigManagerTest, ParseJsonMergesWithDefaults)
{
  std::string minimal_json = R"({
        "short_break": {
            "enabled": true,
            "interval_seconds": 300,
            "duration_seconds": 15
        }
    })";

  auto result = config_manager_->ParseJson(minimal_json);

  ASSERT_TRUE(result.has_value());
  EXPECT_FALSE(result->short_break.messages.empty());
  EXPECT_TRUE(result->theme.follow_system);
  EXPECT_FALSE(result->theme.dark_mode);
}

/// @test ParseJson reads theme configuration.
TEST_F(ConfigManagerTest, ParseJsonReadsThemeConfig)
{
  std::string json = R"({
        "theme": {
            "follow_system": false,
            "dark_mode": true
        }
    })";

  auto result = config_manager_->ParseJson(json);

  ASSERT_TRUE(result.has_value());
  EXPECT_FALSE(result->theme.follow_system);
  EXPECT_TRUE(result->theme.dark_mode);
}

/// @test ParseJson reads notification configuration.
TEST_F(ConfigManagerTest, ParseJsonReadsNotificationConfig)
{
  std::string json = R"({
        "notification": {
            "enabled": false,
            "warning_seconds": 45,
            "respect_dnd": false,
            "respect_fullscreen": true
        }
    })";

  auto result = config_manager_->ParseJson(json);

  ASSERT_TRUE(result.has_value());
  EXPECT_FALSE(result->notification.enabled);
  EXPECT_EQ(result->notification.warning_time, 45s);
  EXPECT_FALSE(result->notification.respect_dnd);
  EXPECT_TRUE(result->notification.respect_fullscreen);
}

// ============================================================================
// ToJson Tests
// ============================================================================

/// @test ToJson produces valid JSON.
TEST_F(ConfigManagerTest, ToJsonProducesValidJson)
{
  auto config = ConfigManager::GetDefault();
  std::string json = config_manager_->ToJson(config);

  auto result = config_manager_->ParseJson(json);
  EXPECT_TRUE(result.has_value());
}

/// @test ToJson roundtrip preserves values.
TEST_F(ConfigManagerTest, ToJsonRoundtripPreservesValues)
{
  auto original = ConfigManager::GetDefault();
  original.short_break.interval = 123s;
  original.overlay.opacity = 0.5f;
  original.theme.follow_system = false;
  original.theme.dark_mode = true;
  original.notification.respect_fullscreen = true;

  std::string json = config_manager_->ToJson(original);
  auto parsed = config_manager_->ParseJson(json);

  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed->short_break.interval, 123s);
  EXPECT_FLOAT_EQ(parsed->overlay.opacity, 0.5f);
  EXPECT_FALSE(parsed->theme.follow_system);
  EXPECT_TRUE(parsed->theme.dark_mode);
  EXPECT_TRUE(parsed->notification.respect_fullscreen);
}

// ============================================================================
// File Operations Tests
// ============================================================================

/// @test Load reads configuration from file.
TEST_F(ConfigManagerTest, LoadReadsFromFile)
{
  std::string json = R"({
        "short_break": {
            "enabled": true,
            "interval_seconds": 400,
            "duration_seconds": 25,
            "messages": ["File message"]
        }
    })";
  auto path = CreateTestFile(json);

  auto result = config_manager_->Load(path);

  ASSERT_TRUE(result.has_value());
  EXPECT_EQ(result->short_break.interval, 400s);
}

/// @test Load returns error for non-existent file.
TEST_F(ConfigManagerTest, LoadReturnsErrorForNonExistentFile)
{
  auto result = config_manager_->Load(test_dir_ / "nonexistent.json");

  EXPECT_FALSE(result.has_value());
  EXPECT_TRUE(result.error().message.find("not found") != std::string::npos);
}

/// @test Load rejects a file with invalid UTF-8, e.g. one saved as Windows-1252.
TEST_F(ConfigManagerTest, LoadRejectsInvalidUtf8File)
{
  auto path = CreateTestFile("{\"short_break\":{\"messages\":[\"K\xE4se\"]}}");

  auto result = config_manager_->Load(path);

  ASSERT_FALSE(result.has_value());
  EXPECT_NE(result.error().message.find("invalid_utf8"), std::string::npos)
      << result.error().message;
}

/// @test Save writes configuration to file.
TEST_F(ConfigManagerTest, SaveWritesToFile)
{
  auto config = ConfigManager::GetDefault();
  auto path = test_dir_ / "saved_config.json";

  auto result = config_manager_->Save(config, path);

  EXPECT_TRUE(result.has_value());
  EXPECT_TRUE(std::filesystem::exists(path));
}

/// @test Save creates parent directories.
TEST_F(ConfigManagerTest, SaveCreatesParentDirectories)
{
  auto config = ConfigManager::GetDefault();
  auto path = test_dir_ / "subdir" / "nested" / "config.json";

  auto result = config_manager_->Save(config, path);

  EXPECT_TRUE(result.has_value());
  EXPECT_TRUE(std::filesystem::exists(path));
}

/// @test Save rejects invalid configuration.
TEST_F(ConfigManagerTest, SaveRejectsInvalidConfig)
{
  auto config = ConfigManager::GetDefault();
  config.overlay.opacity = 2.0f;
  auto path = test_dir_ / "invalid_config.json";

  auto result = config_manager_->Save(config, path);

  EXPECT_FALSE(result.has_value());
}

/// @test Save replaces an existing file and leaves no temporary file behind.
TEST_F(ConfigManagerTest, SaveReplacesExistingFileWithoutLeavingATempFile)
{
  auto path = CreateTestFile("{\"old\": true}", "config.json");
  auto config = ConfigManager::GetDefault();
  config.short_break.interval = 777s;

  ASSERT_TRUE(config_manager_->Save(config, path));

  auto loaded = config_manager_->Load(path);
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->short_break.interval, 777s);
  EXPECT_FALSE(std::filesystem::exists(test_dir_ / "config.json.tmp"));
}

/// @test A save that cannot write the new file leaves the old file as it was.
TEST_F(ConfigManagerTest, SaveKeepsTheOldFileWhenTheNewOneCannotBeWritten)
{
  auto original = ConfigManager::GetDefault();
  original.short_break.interval = 555s;
  const auto path = test_dir_ / "config.json";
  ASSERT_TRUE(config_manager_->Save(original, path));
  // A folder where the temporary file goes makes writing it fail.
  std::filesystem::create_directories(test_dir_ / "config.json.tmp");

  auto changed = original;
  changed.short_break.interval = 444s;
  const auto result = config_manager_->Save(changed, path);

  EXPECT_FALSE(result.has_value());
  auto loaded = config_manager_->Load(path);
  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->short_break.interval, 555s);
}

/// @test Save and Load work in a folder whose name no ANSI code page can hold.
TEST_F(ConfigManagerTest, SaveAndLoadWorkInAFolderOutsideTheAnsiCodePage)
{
  const auto path =
      test_dir_ / std::filesystem::path(u8"\u0416\u65E5\U0001F600") / "BlinkBreak" / "config.json";
  auto original = ConfigManager::GetDefault();
  original.short_break.interval = 999s;

  const auto saved = config_manager_->Save(original, path);
  ASSERT_TRUE(saved.has_value()) << saved.error().message;
  auto loaded = config_manager_->Load(path);

  ASSERT_TRUE(loaded.has_value()) << loaded.error().message;
  EXPECT_EQ(loaded->short_break.interval, 999s);
}

#ifdef _WIN32
/// @test GetDefaultPath keeps an APPDATA folder name that no ANSI code page can hold.
TEST_F(ConfigManagerTest, GetDefaultPathKeepsAppDataOutsideTheAnsiCodePage)
{
  wchar_t* saved = nullptr;
  std::size_t length = 0;
  ASSERT_EQ(_wdupenv_s(&saved, &length, L"APPDATA"), 0);
  const std::wstring old_value = saved != nullptr ? saved : L"";
  std::free(saved);

  const std::wstring appdata = L"C:\\Users\\\u0416\u65E5\U0001F600\\AppData\\Roaming";
  ASSERT_EQ(_wputenv_s(L"APPDATA", appdata.c_str()), 0);
  const auto path = ConfigManager::GetDefaultPath();
  _wputenv_s(L"APPDATA", old_value.c_str());

  EXPECT_EQ(path, std::filesystem::path(appdata) / L"BlinkBreak" / L"config.json");
}
#endif

/// @test Load and Save roundtrip.
TEST_F(ConfigManagerTest, LoadSaveRoundtrip)
{
  auto original = ConfigManager::GetDefault();
  original.short_break.interval = 999s;
  auto path = test_dir_ / "roundtrip.json";

  auto save_result = config_manager_->Save(original, path);
  EXPECT_TRUE(save_result);
  auto loaded = config_manager_->Load(path);

  ASSERT_TRUE(loaded.has_value());
  EXPECT_EQ(loaded->short_break.interval, 999s);
}

// ============================================================================
// Validation Tests
// ============================================================================

/// @test Validate detects invalid break interval.
TEST_F(ConfigManagerTest, ValidateDetectsInvalidBreakInterval)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.interval = Duration::zero();

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  EXPECT_TRUE(errors[0].field.find("interval") != std::string::npos);
}

/// @test Validate detects break duration >= interval.
TEST_F(ConfigManagerTest, ValidateDetectsDurationGreaterThanInterval)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.duration = config.short_break.interval;

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
}

/// @test Validate detects invalid opacity.
TEST_F(ConfigManagerTest, ValidateDetectsInvalidOpacity)
{
  auto config = ConfigManager::GetDefault();
  config.overlay.opacity = 1.5f;

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  EXPECT_TRUE(errors[0].field.find("opacity") != std::string::npos);
}

/// @test Validate detects empty messages.
TEST_F(ConfigManagerTest, ValidateDetectsEmptyMessages)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.messages.clear();

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  EXPECT_TRUE(errors[0].field.find("messages") != std::string::npos);
}

/// @test Validate skips disabled breaks.
TEST_F(ConfigManagerTest, ValidateSkipsDisabledBreaks)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.enabled = false;
  config.short_break.interval = Duration::zero();

  auto errors = config_manager_->Validate(config);

  for (const auto& error : errors)
  {
    EXPECT_TRUE(error.field.find("short_break.interval") == std::string::npos);
  }
}

/// @test Validate detects long break interval <= short break interval.
TEST_F(ConfigManagerTest, ValidateDetectsLongBreakShorterThanShort)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.interval = 3600s;
  config.long_break.interval = 1800s;

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
}

/// @test Validate detects invalid idle threshold.
TEST_F(ConfigManagerTest, ValidateDetectsInvalidIdleThreshold)
{
  auto config = ConfigManager::GetDefault();
  config.idle.enabled = true;
  config.idle.threshold = Duration::zero();

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  EXPECT_TRUE(errors[0].field.find("idle") != std::string::npos);
}

/// @test Validate detects invalid snooze duration.
TEST_F(ConfigManagerTest, ValidateDetectsInvalidSnoozeDuration)
{
  auto config = ConfigManager::GetDefault();
  config.overlay.allow_snooze = true;
  config.overlay.snooze_duration = Duration::zero();

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  EXPECT_TRUE(errors[0].field.find("snooze") != std::string::npos);
}

// ============================================================================
// Reset Breaks on Idle Tests
// ============================================================================

/// @test Reset-on-idle defaults are correct.
TEST_F(ConfigManagerTest, ResetOnIdleDefaults)
{
  auto config = ConfigManager::GetDefault();

  EXPECT_TRUE(config.idle.reset_short_on_idle);
  EXPECT_EQ(config.idle.reset_short_threshold, 1200s);  // 20 minutes
  EXPECT_TRUE(config.idle.reset_long_on_idle);
  EXPECT_EQ(config.idle.reset_long_threshold, 1200s);  // 20 minutes
}

/// @test Validate detects short reset threshold <= regular idle threshold.
TEST_F(ConfigManagerTest, ValidateDetectsResetShortOnIdleThresholdTooSmall)
{
  auto config = ConfigManager::GetDefault();
  config.idle.enabled = true;
  config.idle.threshold = 180s;
  config.idle.reset_short_on_idle = true;
  config.idle.reset_short_threshold = 60s;  // Less than regular threshold
  config.idle.reset_long_on_idle = false;

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  bool found_reset_threshold_error = false;
  for (const auto& error : errors)
  {
    if (error.field.find("reset_short_threshold") != std::string::npos)
    {
      found_reset_threshold_error = true;
      break;
    }
  }
  EXPECT_TRUE(found_reset_threshold_error);
}

/// @test Validate detects long reset threshold <= regular idle threshold.
TEST_F(ConfigManagerTest, ValidateDetectsResetLongOnIdleThresholdTooSmall)
{
  auto config = ConfigManager::GetDefault();
  config.idle.enabled = true;
  config.idle.threshold = 180s;
  config.idle.reset_long_on_idle = true;
  config.idle.reset_long_threshold = 60s;  // Less than regular threshold
  config.idle.reset_short_on_idle = false;

  auto errors = config_manager_->Validate(config);

  EXPECT_FALSE(errors.empty());
  bool found_reset_threshold_error = false;
  for (const auto& error : errors)
  {
    if (error.field.find("reset_long_threshold") != std::string::npos)
    {
      found_reset_threshold_error = true;
      break;
    }
  }
  EXPECT_TRUE(found_reset_threshold_error);
}

/// @test Validate accepts reset thresholds > regular idle threshold.
TEST_F(ConfigManagerTest, ValidateAcceptsValidResetOnIdleThresholds)
{
  auto config = ConfigManager::GetDefault();
  config.idle.enabled = true;
  config.idle.threshold = 180s;
  config.idle.reset_short_on_idle = true;
  config.idle.reset_short_threshold = 1200s;  // Greater than regular threshold
  config.idle.reset_long_on_idle = true;
  config.idle.reset_long_threshold = 1200s;  // Greater than regular threshold

  auto errors = config_manager_->Validate(config);

  // Should not have reset_threshold errors
  for (const auto& error : errors)
  {
    EXPECT_TRUE(error.field.find("reset_short_threshold") == std::string::npos &&
                error.field.find("reset_long_threshold") == std::string::npos)
        << "Unexpected reset threshold error: " << error.message;
  }
}

/// @test Validate skips reset-on-idle validation when disabled.
TEST_F(ConfigManagerTest, ValidateSkipsResetOnIdleWhenDisabled)
{
  auto config = ConfigManager::GetDefault();
  config.idle.enabled = true;
  config.idle.threshold = 180s;
  config.idle.reset_short_on_idle = false;
  config.idle.reset_short_threshold = 60s;  // Invalid but should be skipped
  config.idle.reset_long_on_idle = false;
  config.idle.reset_long_threshold = 60s;  // Invalid but should be skipped

  auto errors = config_manager_->Validate(config);

  // Should not have reset_threshold errors because feature is disabled
  for (const auto& error : errors)
  {
    EXPECT_TRUE(error.field.find("reset_short_threshold") == std::string::npos &&
                error.field.find("reset_long_threshold") == std::string::npos)
        << "Unexpected reset_threshold error when disabled: " << error.message;
  }
}

/// @test ParseJson reads reset-on-idle settings.
TEST_F(ConfigManagerTest, ParseJsonReadsResetOnIdleConfig)
{
  std::string json = R"({
        "idle": {
            "enabled": true,
            "threshold_seconds": 180,
            "pause_on_idle": true,
            "reset_short_on_idle": false,
            "reset_short_threshold_seconds": 900,
            "reset_long_on_idle": true,
            "reset_long_threshold_seconds": 1800
        }
    })";

  auto result = config_manager_->ParseJson(json);
  ASSERT_TRUE(result.has_value());

  EXPECT_FALSE(result->idle.reset_short_on_idle);
  EXPECT_EQ(result->idle.reset_short_threshold, 900s);
  EXPECT_TRUE(result->idle.reset_long_on_idle);
  EXPECT_EQ(result->idle.reset_long_threshold, 1800s);
}

/// @test ToJson roundtrip preserves reset-on-idle values.
TEST_F(ConfigManagerTest, ToJsonRoundtripPreservesResetOnIdleValues)
{
  auto config = ConfigManager::GetDefault();
  config.idle.reset_short_on_idle = false;
  config.idle.reset_short_threshold = 1800s;  // 30 minutes
  config.idle.reset_long_on_idle = true;
  config.idle.reset_long_threshold = 2400s;  // 40 minutes

  auto json = config_manager_->ToJson(config);
  auto result = config_manager_->ParseJson(json);

  ASSERT_TRUE(result.has_value());
  EXPECT_FALSE(result->idle.reset_short_on_idle);
  EXPECT_EQ(result->idle.reset_short_threshold, 1800s);
  EXPECT_TRUE(result->idle.reset_long_on_idle);
  EXPECT_EQ(result->idle.reset_long_threshold, 2400s);
}

// ============================================================================
// Unknown Settings and Repair Tests
// ============================================================================

/// @test Settings of a newer version do not cost the user the settings this version knows.
TEST_F(ConfigManagerTest, LoadIgnoresUnknownSettings)
{
  const auto path = CreateTestFile(
      R"({"short_break": {"interval_seconds": 900, "color": "red"}, "new_section": {"a": [1]}})");

  const auto config = config_manager_->Load(path);

  ASSERT_TRUE(config.has_value()) << config.error().message;
  EXPECT_EQ(config->short_break.interval, 900s);
  EXPECT_EQ(config->short_break.duration, ConfigManager::GetDefault().short_break.duration);
}

/// @test A config from before these settings existed gets their defaults.
TEST_F(ConfigManagerTest, SoundIsOffAndStatisticsAreOnByDefault)
{
  const auto config = config_manager_->ParseJson("{}");

  ASSERT_TRUE(config.has_value());
  EXPECT_FALSE(config->sound.enabled);
  EXPECT_TRUE(config->statistics.enabled);
  EXPECT_EQ(config->pause.tomorrow_starts_at, "06:00");
}

/// @test The sound, pause and statistics settings survive saving and loading.
TEST_F(ConfigManagerTest, RoundtripPreservesSoundPauseAndStatistics)
{
  auto config = ConfigManager::GetDefault();
  config.sound.enabled = true;
  config.sound.break_end = "bowl";
  config.pause.tomorrow_starts_at = "04:30";
  config.statistics.enabled = false;

  const auto parsed = config_manager_->ParseJson(config_manager_->ToJson(config));

  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(*parsed, config);
}

/// @test The shipped default_config.json has the values of GetDefault().
TEST_F(ConfigManagerTest, DefaultConfigFileMatchesTheDefaults)
{
  const auto config = config_manager_->Load(std::filesystem::path(BLINKBREAK_RESOURCES_DIR) /
                                            "config" / "default_config.json");

  ASSERT_TRUE(config.has_value()) << config.error().message;
  EXPECT_EQ(*config, ConfigManager::GetDefault());
}

TEST_F(ConfigManagerTest, ValidateDetectsAnInvalidTimeOfDay)
{
  auto config = ConfigManager::GetDefault();
  config.pause.tomorrow_starts_at = "25:00";

  const auto errors = config_manager_->Validate(config);

  ASSERT_EQ(errors.size(), 1U);
  EXPECT_EQ(errors[0].field, "pause.tomorrow_starts_at");
}

TEST_F(ConfigManagerTest, RepairLeavesAValidConfigAlone)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.interval = 700s;
  const auto before = config;

  EXPECT_TRUE(config_manager_->Repair(config).empty());
  EXPECT_EQ(config, before);
}

/// @test Only the setting that is wrong gets its default.
TEST_F(ConfigManagerTest, RepairKeepsEverySettingThatIsFine)
{
  auto config = ConfigManager::GetDefault();
  config.short_break.interval = 700s;
  config.short_break.messages.clear();
  config.overlay.allow_skip = false;

  const auto errors = config_manager_->Repair(config);

  ASSERT_EQ(errors.size(), 1U);
  EXPECT_EQ(errors[0].field, "short_break.messages");
  EXPECT_EQ(config.short_break.messages, ConfigManager::GetDefault().short_break.messages);
  EXPECT_EQ(config.short_break.interval, 700s);
  EXPECT_FALSE(config.overlay.allow_skip);
}

/// @test Whatever is wrong, the repaired config can be used.
TEST_F(ConfigManagerTest, RepairedConfigIsAlwaysValid)
{
  using Break = std::function<void(AppConfig&)>;
  const std::vector<Break> ways{
      [](AppConfig& c) { c.short_break.interval = 0s; },
      [](AppConfig& c) { c.short_break.duration = -5s; },
      [](AppConfig& c) { c.long_break.duration = c.long_break.interval; },
      [](AppConfig& c) { c.long_break.messages.clear(); },
      // The default long interval of an hour is still below this short one.
      [](AppConfig& c)
      {
        c.short_break.interval = 7200s;
        c.long_break.interval = 0s;
      },
      [](AppConfig& c) { c.idle.threshold = 0s; },
      [](AppConfig& c) { c.idle.threshold = 5000s; },
      [](AppConfig& c) { c.idle.reset_long_threshold = 0s; },
      [](AppConfig& c) { c.notification.warning_time = -1s; },
      [](AppConfig& c) { c.overlay.opacity = 7.0F; },
      [](AppConfig& c) { c.overlay.snooze_duration = 0s; },
      [](AppConfig& c) { c.pause.tomorrow_starts_at = "soon"; },
  };

  auto all = ConfigManager::GetDefault();
  for (std::size_t i = 0; i < ways.size(); ++i)
  {
    auto config = ConfigManager::GetDefault();
    ways[i](config);
    ways[i](all);
    EXPECT_FALSE(config_manager_->Repair(config).empty()) << "way " << i;
    EXPECT_TRUE(config_manager_->Validate(config).empty()) << "way " << i;
  }
  EXPECT_FALSE(config_manager_->Repair(all).empty());
  EXPECT_TRUE(config_manager_->Validate(all).empty());
}

/// @test The copy has the text of the file, and a newer copy replaces an older one.
TEST_F(ConfigManagerTest, KeepBrokenCopyKeepsTheFileAndItsLatestText)
{
  const auto path = CreateTestFile("first");
  ASSERT_FALSE(ConfigManager::KeepBrokenCopy(path));
  CreateTestFile("second");
  ASSERT_FALSE(ConfigManager::KeepBrokenCopy(path));

  std::ifstream copy(test_dir_ / "test_config.json.broken");
  EXPECT_EQ(std::string(std::istreambuf_iterator<char>(copy), {}), "second");
  EXPECT_TRUE(std::filesystem::exists(path));
}

}  // namespace
}  // namespace blinkbreak
