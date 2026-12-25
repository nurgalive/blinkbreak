// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_settings_dialog.cpp
/// @brief UI tests for embedded settings properties on MainWindow.

#include <slint-platform.h>

#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "main_window.h"
#include "ui_test_utils.hpp"

namespace blinkbreak::ui_test
{
namespace
{
using ui_test_main_window::CallApp;
using ui_test_main_window::MainWindow;

constexpr const char* kTabKey = "\t";
constexpr const char* kBacktabKey = "\x19";
constexpr const char* kReturnKey = "\n";
constexpr const char* kSpaceKey = " ";
constexpr const char* kLeftKey = "\xEF\x9C\x82";   // U+F702, Slint's Key.LeftArrow
constexpr const char* kRightKey = "\xEF\x9C\x83";  // U+F703, Slint's Key.RightArrow

/// More than the settings tab has fields, so a walk through it reaches every one.
constexpr int kFieldCount = 60;

/// Runs pending `changed` handlers, as the event loop does before it handles input.
void RunChangeHandlers()
{
  slint::platform::update_timers_and_animations();
}

/// Presses and releases a key in the window that has the keyboard focus.
void PressKey(const slint::ComponentHandle<MainWindow>& window, const char* key)
{
  window->window().dispatch_key_press_event(key);
  window->window().dispatch_key_release_event(key);
}

/// Switches to the settings tab and moves the keyboard focus to its first number field, the
/// short-break interval, which then shows "2".
/// @return False if the field never got the focus.
bool FocusShortIntervalField(const slint::ComponentHandle<MainWindow>& window)
{
  window->set_current_tab(2);
  // The tab bar comes first in the focus chain. Tab navigation selects the whole text of a line
  // edit, so typing replaces it and shows which field has the focus.
  for (int attempt = 0; attempt < 5; ++attempt)
  {
    PressKey(window, kTabKey);
    PressKey(window, "2");
    if (ToStdString(window->get_short_interval_minutes()) == "2")
    {
      return true;
    }
  }
  return false;
}

/// Moves the keyboard focus to the first field of the settings tab, the Short breaks switch.
/// @return False if the short-break interval after it never got the focus.
bool FocusFirstSwitch(const slint::ComponentHandle<MainWindow>& window)
{
  if (!FocusShortIntervalField(window))
  {
    return false;
  }
  PressKey(window, kBacktabKey);
  return true;
}

/// Moves the keyboard focus forward until it reaches the dimming slider, the first field that
/// handles the right arrow key, and leaves the dimming as it was.
/// @return False if the slider was never reached.
bool FocusDimmingSlider(const slint::ComponentHandle<MainWindow>& window)
{
  if (!FocusFirstSwitch(window))
  {
    return false;
  }
  for (int step = 0; step < kFieldCount; ++step)
  {
    PressKey(window, kTabKey);
    const float before = window->get_overlay_dimming();
    PressKey(window, kRightKey);
    if (window->get_overlay_dimming() != before)
    {
      PressKey(window, kLeftKey);
      return true;
    }
  }
  return false;
}

constexpr size_t kSwitchCount = 19;
using Switches = std::array<bool, kSwitchCount>;

/// Reads every settings switch, in the order of the settings tab.
Switches ReadSwitches(const slint::ComponentHandle<MainWindow>& window)
{
  return {window->get_short_enabled(),
          window->get_long_enabled(),
          window->get_overlay_all_monitors(),
          window->get_overlay_allow_skip(),
          window->get_overlay_allow_snooze(),
          window->get_sound_enabled(),
          window->get_notification_enabled(),
          window->get_idle_enabled(),
          window->get_idle_pause_on_idle(),
          window->get_idle_show_timer(),
          window->get_idle_reset_short_on_idle(),
          window->get_idle_reset_long_on_idle(),
          window->get_notification_respect_dnd(),
          window->get_notification_respect_fullscreen(),
          window->get_notification_hold_during_calls(),
          window->get_start_with_windows(),
          window->get_start_minimized(),
          window->get_auto_start(),
          window->get_statistics_enabled()};
}

/// The theme choice as the settings tab shows it: 0 follows the system, 1 is light, 2 is dark.
int ReadThemeChoice(const slint::ComponentHandle<MainWindow>& window)
{
  if (window->get_settings_theme_follow_system())
  {
    return 0;
  }
  return window->get_settings_theme_dark_mode() ? 2 : 1;
}

/// Moves the keyboard focus forward until it reaches the theme choice, the only field that
/// handles the right arrow key: a line edit only moves its cursor and a switch ignores it.
/// @return False if the theme choice was never reached.
bool FocusThemeChoice(const slint::ComponentHandle<MainWindow>& window)
{
  if (!FocusShortIntervalField(window))
  {
    return false;
  }
  for (int step = 0; step < kFieldCount; ++step)
  {
    PressKey(window, kTabKey);
    const int before = ReadThemeChoice(window);
    PressKey(window, kRightKey);
    if (ReadThemeChoice(window) != before)
    {
      // Undo the probe, so the caller starts from the choice it set.
      PressKey(window, kLeftKey);
      return true;
    }
  }
  return false;
}

/// Presses Tab and then @p key in every field of the focus chain once over.
void PressInEveryField(const slint::ComponentHandle<MainWindow>& window, const char* key)
{
  for (int step = 0; step < kFieldCount; ++step)
  {
    PressKey(window, kTabKey);
    PressKey(window, key);
  }
}

int CountDifferences(const Switches& before, const Switches& after)
{
  int differences = 0;
  for (size_t i = 0; i < before.size(); ++i)
  {
    differences += before[i] != after[i] ? 1 : 0;
  }
  return differences;
}

TEST(SettingsViewUiTest, DefaultValuesAreAvailable)
{
  auto window = MainWindow::create();

  EXPECT_EQ(ToStdString(window->get_short_interval_minutes()), "10");
  EXPECT_EQ(ToStdString(window->get_short_duration_seconds()), "20");
  EXPECT_EQ(ToStdString(window->get_long_interval_minutes()), "60");
  EXPECT_EQ(ToStdString(window->get_long_duration_minutes()), "5");
  EXPECT_EQ(ToStdString(window->get_snooze_duration_minutes()), "5");
  EXPECT_TRUE(window->get_short_enabled());
  EXPECT_TRUE(window->get_long_enabled());
  EXPECT_TRUE(window->get_overlay_allow_skip());
  EXPECT_TRUE(window->get_overlay_allow_snooze());
  EXPECT_FALSE(window->get_start_minimized());
  EXPECT_TRUE(window->get_auto_start());
  EXPECT_EQ(ToStdString(window->get_validation_error()), "");
  EXPECT_FALSE(window->get_has_validation_error());
}

TEST(SettingsViewUiTest, ValuesRoundTrip)
{
  auto window = MainWindow::create();

  window->set_short_interval_minutes("15");
  window->set_short_duration_seconds("30");
  window->set_long_interval_minutes("90");
  window->set_long_duration_minutes("10");
  window->set_snooze_duration_minutes("7");

  EXPECT_EQ(ToStdString(window->get_short_interval_minutes()), "15");
  EXPECT_EQ(ToStdString(window->get_short_duration_seconds()), "30");
  EXPECT_EQ(ToStdString(window->get_long_interval_minutes()), "90");
  EXPECT_EQ(ToStdString(window->get_long_duration_minutes()), "10");
  EXPECT_EQ(ToStdString(window->get_snooze_duration_minutes()), "7");
}

TEST(SettingsViewUiTest, ValidationErrorUpdatesFlag)
{
  auto window = MainWindow::create();

  window->set_validation_error("");
  EXPECT_FALSE(window->get_has_validation_error());

  window->set_validation_error("Invalid input");
  EXPECT_TRUE(window->get_has_validation_error());
  EXPECT_EQ(ToStdString(window->get_validation_error()), "Invalid input");
}

TEST(SettingsViewUiTest, OverlayAllMonitorsRoundTrip)
{
  auto window = MainWindow::create();

  EXPECT_TRUE(window->get_overlay_all_monitors());
  window->set_overlay_all_monitors(false);
  EXPECT_FALSE(window->get_overlay_all_monitors());
  window->set_overlay_all_monitors(true);
  EXPECT_TRUE(window->get_overlay_all_monitors());
}

TEST(SettingsViewUiTest, IdleDetectionRoundTrip)
{
  auto window = MainWindow::create();

  EXPECT_TRUE(window->get_idle_enabled());
  EXPECT_EQ(ToStdString(window->get_idle_threshold_minutes()), "3");
  EXPECT_TRUE(window->get_idle_pause_on_idle());

  window->set_idle_enabled(false);
  window->set_idle_threshold_minutes("5");
  window->set_idle_pause_on_idle(false);
  window->set_idle_reset_short_on_idle(false);
  window->set_idle_reset_short_threshold_minutes("30");
  window->set_idle_reset_long_on_idle(false);
  window->set_idle_reset_long_threshold_minutes("45");

  EXPECT_FALSE(window->get_idle_enabled());
  EXPECT_EQ(ToStdString(window->get_idle_threshold_minutes()), "5");
  EXPECT_FALSE(window->get_idle_pause_on_idle());
  EXPECT_FALSE(window->get_idle_reset_short_on_idle());
  EXPECT_EQ(ToStdString(window->get_idle_reset_short_threshold_minutes()), "30");
  EXPECT_FALSE(window->get_idle_reset_long_on_idle());
  EXPECT_EQ(ToStdString(window->get_idle_reset_long_threshold_minutes()), "45");
}

TEST(SettingsViewUiTest, ThemeSettingsRoundTrip)
{
  auto window = MainWindow::create();

  EXPECT_TRUE(window->get_settings_theme_follow_system());
  EXPECT_FALSE(window->get_settings_theme_dark_mode());

  window->set_settings_theme_follow_system(false);
  window->set_settings_theme_dark_mode(true);

  EXPECT_FALSE(window->get_settings_theme_follow_system());
  EXPECT_TRUE(window->get_settings_theme_dark_mode());
}

TEST(SettingsViewUiTest, NotificationSettingsRoundTrip)
{
  auto window = MainWindow::create();

  EXPECT_TRUE(window->get_notification_enabled());
  EXPECT_EQ(ToStdString(window->get_notification_warning_seconds()), "30");
  EXPECT_TRUE(window->get_notification_respect_dnd());
  EXPECT_FALSE(window->get_notification_respect_fullscreen());
  EXPECT_TRUE(window->get_notification_hold_during_calls());

  window->set_notification_enabled(false);
  window->set_notification_warning_seconds("60");
  window->set_notification_respect_dnd(false);
  window->set_notification_respect_fullscreen(true);
  window->set_notification_hold_during_calls(false);

  EXPECT_FALSE(window->get_notification_enabled());
  EXPECT_EQ(ToStdString(window->get_notification_warning_seconds()), "60");
  EXPECT_FALSE(window->get_notification_respect_dnd());
  EXPECT_TRUE(window->get_notification_respect_fullscreen());
  EXPECT_FALSE(window->get_notification_hold_during_calls());
}

TEST(SettingsViewUiTest, SettingsChangedCallbackInvokes)
{
  auto window = MainWindow::create();

  CallbackSpy settings_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });

  window->invoke_settings_changed();

  EXPECT_EQ(settings_spy.count, 1);
}

// AppController fills in the settings tab from C++ at startup and when the tab is opened.
// That must not count as a change, or the rounded values shown would be saved back.
TEST(SettingsViewUiTest, SettingPropertiesFromCodeDoesNotInvokeSettingsChanged)
{
  auto window = MainWindow::create();

  CallbackSpy settings_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  window->on_start_with_windows_changed([&settings_spy]() { settings_spy(); });

  window->set_short_enabled(false);
  window->set_short_interval_minutes("1");
  window->set_short_duration_seconds("4");
  window->set_long_enabled(false);
  window->set_long_interval_minutes("2");
  window->set_long_duration_minutes("8");
  window->set_snooze_duration_minutes("1");
  window->set_overlay_all_monitors(false);
  window->set_overlay_dimming(40);
  window->set_overlay_allow_skip(false);
  window->set_overlay_allow_snooze(false);
  window->set_start_with_windows(true);
  window->set_start_minimized(true);
  window->set_auto_start(true);
  window->set_settings_theme_follow_system(false);
  window->set_settings_theme_dark_mode(true);
  window->set_notification_enabled(false);
  window->set_notification_warning_seconds("10");
  window->set_notification_respect_dnd(false);
  window->set_notification_respect_fullscreen(true);
  window->set_notification_hold_during_calls(false);
  window->set_idle_enabled(false);
  window->set_idle_threshold_minutes("1");
  window->set_idle_pause_on_idle(false);
  window->set_idle_show_timer(true);
  window->set_idle_reset_short_on_idle(false);
  window->set_idle_reset_short_threshold_minutes("1");
  window->set_idle_reset_long_on_idle(false);
  window->set_idle_reset_long_threshold_minutes("1");
  RunChangeHandlers();

  EXPECT_EQ(settings_spy.count, 0);
}

// Typing "25" must not save "2" first: a number field commits on Enter or when it loses focus.
TEST(SettingsViewUiTest, NumberFieldCommitsOnEnterAndFocusLossNotWhileTyping)
{
  auto window = MainWindow::create();

  CallbackSpy settings_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });

  ASSERT_TRUE(FocusShortIntervalField(window));
  PressKey(window, "5");
  RunChangeHandlers();
  EXPECT_EQ(ToStdString(window->get_short_interval_minutes()), "25");
  EXPECT_EQ(settings_spy.count, 0);

  PressKey(window, kReturnKey);
  RunChangeHandlers();
  EXPECT_EQ(settings_spy.count, 1);

  PressKey(window, kTabKey);
  RunChangeHandlers();
  EXPECT_EQ(settings_spy.count, 2);
}

TEST(SettingsViewUiTest, EverySwitchInvokesSettingsChangedWhenToggled)
{
  auto window = MainWindow::create();

  CallbackSpy settings_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  // Start with Windows is not saved in the config and reports through a callback of its own.
  window->on_start_with_windows_changed([&settings_spy]() { settings_spy(); });

  // The idle switches below Detect idle time are disabled while it is off. Starting with it off,
  // the walk turns it on before it reaches them, so every switch is toggled once.
  window->set_idle_enabled(false);
  ASSERT_TRUE(FocusFirstSwitch(window));
  const auto initial = ReadSwitches(window);

  // Walk the focus chain and press Space on each field. A switch must report the change at once;
  // a number field only gets a space typed into it. The walk ends at the last switch, before the
  // tab bar, where Space would select the Timer tab.
  int toggled_switches = 0;
  for (int step = 0; step < kFieldCount && toggled_switches < static_cast<int>(kSwitchCount);
       ++step)
  {
    if (step > 0)
    {
      PressKey(window, kTabKey);
    }
    RunChangeHandlers();
    const int calls_before = settings_spy.count;
    const auto before = ReadSwitches(window);

    PressKey(window, kSpaceKey);

    const auto after = ReadSwitches(window);
    if (before != after)
    {
      ++toggled_switches;
      EXPECT_EQ(CountDifferences(before, after), 1) << "step " << step;
      EXPECT_EQ(settings_spy.count, calls_before + 1) << "step " << step;
    }
  }

  EXPECT_EQ(toggled_switches, static_cast<int>(kSwitchCount));
  EXPECT_EQ(CountDifferences(initial, ReadSwitches(window)), static_cast<int>(kSwitchCount));
}

// The theme is one choice of System, Light and Dark, stored as the two theme properties.
TEST(SettingsViewUiTest, ThemeChoiceSetsBothThemePropertiesAndSaves)
{
  auto window = MainWindow::create();
  CallbackSpy settings_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  ASSERT_TRUE(FocusThemeChoice(window));
  ASSERT_EQ(ReadThemeChoice(window), 0);

  int calls_before = settings_spy.count;
  PressKey(window, kRightKey);
  EXPECT_FALSE(window->get_settings_theme_follow_system());
  EXPECT_FALSE(window->get_settings_theme_dark_mode());
  EXPECT_EQ(settings_spy.count, calls_before + 1);

  PressKey(window, kRightKey);
  EXPECT_FALSE(window->get_settings_theme_follow_system());
  EXPECT_TRUE(window->get_settings_theme_dark_mode());
  EXPECT_EQ(settings_spy.count, calls_before + 2);

  // Dark is the last option: nothing changes and nothing is saved.
  PressKey(window, kRightKey);
  EXPECT_EQ(ReadThemeChoice(window), 2);
  EXPECT_EQ(settings_spy.count, calls_before + 2);

  // Following the system again keeps the dark-mode choice for later.
  calls_before = settings_spy.count;
  PressKey(window, kLeftKey);
  PressKey(window, kLeftKey);
  EXPECT_TRUE(window->get_settings_theme_follow_system());
  EXPECT_FALSE(window->get_settings_theme_dark_mode());
  EXPECT_EQ(settings_spy.count, calls_before + 2);
}

// AppController sets the theme properties whenever the tab is filled in. The choice keeps no
// selection of its own, so it moves on from what was set, not from what was last chosen.
TEST(SettingsViewUiTest, ThemeChoiceStartsFromValuesSetFromCode)
{
  auto window = MainWindow::create();
  ASSERT_TRUE(FocusThemeChoice(window));
  PressKey(window, kRightKey);
  ASSERT_EQ(ReadThemeChoice(window), 1);

  window->set_settings_theme_follow_system(false);
  window->set_settings_theme_dark_mode(true);
  PressKey(window, kLeftKey);
  EXPECT_EQ(ReadThemeChoice(window), 1);

  window->set_settings_theme_follow_system(true);
  PressKey(window, kRightKey);
  EXPECT_EQ(ReadThemeChoice(window), 1);
}

// A number field whose switch is off has no effect, so it is disabled and keeps its value.
TEST(SettingsViewUiTest, NumberFieldsUnderASwitchThatIsOffCannotBeEdited)
{
  auto window = MainWindow::create();
  window->set_notification_enabled(false);
  window->set_idle_reset_short_on_idle(false);
  ASSERT_TRUE(FocusShortIntervalField(window));

  // Tab selects a field's text, so typing replaces it in every field that takes the focus.
  PressInEveryField(window, "9");

  EXPECT_EQ(ToStdString(window->get_short_duration_seconds()), "9");
  EXPECT_EQ(ToStdString(window->get_notification_warning_seconds()), "30");
  EXPECT_EQ(ToStdString(window->get_idle_threshold_minutes()), "9");
  EXPECT_EQ(ToStdString(window->get_idle_reset_short_threshold_minutes()), "20");
  EXPECT_EQ(ToStdString(window->get_idle_reset_long_threshold_minutes()), "9");
}

TEST(SettingsViewUiTest, IdleFieldsCannotBeEditedWhileIdleDetectionIsOff)
{
  auto window = MainWindow::create();
  window->set_idle_enabled(false);
  ASSERT_TRUE(FocusShortIntervalField(window));

  PressInEveryField(window, "9");

  EXPECT_EQ(ToStdString(window->get_notification_warning_seconds()), "9");
  EXPECT_EQ(ToStdString(window->get_idle_threshold_minutes()), "3");
  EXPECT_EQ(ToStdString(window->get_idle_reset_short_threshold_minutes()), "20");
  EXPECT_EQ(ToStdString(window->get_idle_reset_long_threshold_minutes()), "20");
}

// The idle switches come after Detect idle time in the focus chain, so walking backwards from
// the theme choice, the last field, reaches them before it can turn idle detection on.
TEST(SettingsViewUiTest, IdleSwitchesCannotBeToggledWhileIdleDetectionIsOff)
{
  auto window = MainWindow::create();
  window->set_idle_enabled(false);
  ASSERT_TRUE(FocusThemeChoice(window));
  const auto initial = ReadSwitches(window);

  bool reached_idle_switch = false;
  for (int step = 0; step < kFieldCount && !reached_idle_switch; ++step)
  {
    PressKey(window, kBacktabKey);
    PressKey(window, kSpaceKey);
    reached_idle_switch = window->get_idle_enabled();
  }

  ASSERT_TRUE(reached_idle_switch);
  EXPECT_EQ(window->get_idle_pause_on_idle(), initial[8]);
  EXPECT_EQ(window->get_idle_show_timer(), initial[9]);
  EXPECT_EQ(window->get_idle_reset_short_on_idle(), initial[10]);
  EXPECT_EQ(window->get_idle_reset_long_on_idle(), initial[11]);
  // The switches after the idle section were reached first and did toggle.
  EXPECT_NE(window->get_notification_respect_dnd(), initial[12]);
  EXPECT_NE(window->get_notification_respect_fullscreen(), initial[13]);
  EXPECT_NE(window->get_notification_hold_during_calls(), initial[14]);
  EXPECT_NE(window->get_start_with_windows(), initial[15]);
  EXPECT_NE(window->get_start_minimized(), initial[16]);
  EXPECT_NE(window->get_auto_start(), initial[17]);
  EXPECT_NE(window->get_statistics_enabled(), initial[18]);
}

// Windows keeps the Start with Windows setting, so its switch must not save the config.
TEST(SettingsViewUiTest, StartWithWindowsHasACallbackOfItsOwn)
{
  auto window = MainWindow::create();
  CallbackSpy settings_spy;
  CallbackSpy windows_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  window->on_start_with_windows_changed([&windows_spy]() { windows_spy(); });
  ASSERT_TRUE(FocusThemeChoice(window));

  // Back from the theme: Keep statistics, Pause until tomorrow ends at, Start breaks
  // automatically, Start in the tray, Start with Windows.
  for (int step = 0; step < 5; ++step)
  {
    PressKey(window, kBacktabKey);
  }
  RunChangeHandlers();  // The time field reports that it lost the focus.
  const int settings_calls = settings_spy.count;
  PressKey(window, kSpaceKey);

  EXPECT_TRUE(window->get_start_with_windows());
  EXPECT_EQ(windows_spy.count, 1);
  EXPECT_EQ(settings_spy.count, settings_calls);
}

// Saving on every step of a drag would rewrite config.json many times a second, so the slider
// saves when it is let go: here, when the arrow key is released.
TEST(SettingsViewUiTest, DimmingSliderSavesWhenTheKeyIsReleased)
{
  auto window = MainWindow::create();
  CallbackSpy settings_spy;
  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  ASSERT_TRUE(FocusDimmingSlider(window));
  ASSERT_FLOAT_EQ(window->get_overlay_dimming(), 70.0F);
  const int calls_before = settings_spy.count;

  window->window().dispatch_key_press_event(kRightKey);
  EXPECT_FLOAT_EQ(window->get_overlay_dimming(), 75.0F);
  EXPECT_EQ(settings_spy.count, calls_before);

  window->window().dispatch_key_release_event(kRightKey);
  EXPECT_EQ(settings_spy.count, calls_before + 1);
}

// AppController sets the dimming whenever the tab is filled in. The slider must move on from
// that value even after the user has moved it, which a one-way binding would not do.
TEST(SettingsViewUiTest, DimmingSliderMovesOnFromAValueSetFromCode)
{
  auto window = MainWindow::create();
  ASSERT_TRUE(FocusDimmingSlider(window));
  PressKey(window, kRightKey);
  ASSERT_FLOAT_EQ(window->get_overlay_dimming(), 75.0F);

  window->set_overlay_dimming(40.0F);
  PressKey(window, kRightKey);

  EXPECT_FLOAT_EQ(window->get_overlay_dimming(), 45.0F);
}

// The interval and length of a break type that is off have no effect, and neither has the snooze
// length while snoozing is not allowed.
TEST(SettingsViewUiTest, BreakFieldsCannotBeEditedWhileTheirSwitchIsOff)
{
  auto short_off = MainWindow::create();
  short_off->set_short_enabled(false);
  short_off->set_overlay_allow_snooze(false);
  short_off->set_current_tab(2);

  PressInEveryField(short_off, "9");

  EXPECT_EQ(ToStdString(short_off->get_short_interval_minutes()), "10");
  EXPECT_EQ(ToStdString(short_off->get_short_duration_seconds()), "20");
  EXPECT_EQ(ToStdString(short_off->get_snooze_duration_minutes()), "5");
  EXPECT_EQ(ToStdString(short_off->get_long_interval_minutes()), "9");
  EXPECT_EQ(ToStdString(short_off->get_long_duration_minutes()), "9");

  auto long_off = MainWindow::create();
  long_off->set_long_enabled(false);
  long_off->set_current_tab(2);

  PressInEveryField(long_off, "9");

  EXPECT_EQ(ToStdString(long_off->get_long_interval_minutes()), "60");
  EXPECT_EQ(ToStdString(long_off->get_long_duration_minutes()), "5");
  EXPECT_EQ(ToStdString(long_off->get_short_interval_minutes()), "9");
  EXPECT_EQ(ToStdString(long_off->get_snooze_duration_minutes()), "9");
}

using Messages = slint::VectorModel<slint::SharedString>;

std::shared_ptr<Messages> MakeMessages(std::vector<slint::SharedString> messages)
{
  return std::make_shared<Messages>(std::move(messages));
}

/// Moves the keyboard focus from the short-break interval to the first message below it, or to the
/// field for a new one if there is none.
void FocusShortMessages(const slint::ComponentHandle<MainWindow>& window)
{
  ASSERT_TRUE(FocusShortIntervalField(window));
  PressKey(window, kTabKey);  // Length
  PressKey(window, kTabKey);  // Restore defaults; Undo is off
  PressKey(window, kTabKey);  // Messages
}

/// Writes down the calls of edit-message, such as "short 0 text".
std::shared_ptr<std::vector<std::string>> RecordEdits(
    const slint::ComponentHandle<MainWindow>& window)
{
  auto edits = std::make_shared<std::vector<std::string>>();
  window->on_edit_message(
      [edits](bool long_breaks, int index, const slint::SharedString& text)
      {
        edits->push_back((long_breaks ? "long " : "short ") + std::to_string(index) + " " +
                         ToStdString(text));
      });
  return edits;
}

TEST(SettingsViewUiTest, AMessageIsSavedOnEnterAndWhenItsFieldLosesTheFocus)
{
  auto window = MainWindow::create();
  window->set_short_messages(MakeMessages({"one", "two"}));
  FocusShortMessages(window);
  RunChangeHandlers();
  const auto edits = RecordEdits(window);

  PressKey(window, "a");
  PressKey(window, "b");
  RunChangeHandlers();
  EXPECT_TRUE(edits->empty()) << "not while typing";

  PressKey(window, kReturnKey);
  EXPECT_EQ(*edits, std::vector<std::string>{"short 0 ab"});

  PressKey(window, "c");
  PressKey(window, kTabKey);
  RunChangeHandlers();
  EXPECT_EQ(*edits, (std::vector<std::string>{"short 0 ab", "short 0 abc"}));
}

// Undo and the trimmed text reach a field that the user has typed in.
TEST(SettingsViewUiTest, AMessageFieldFollowsTheListAfterTyping)
{
  auto window = MainWindow::create();
  const auto messages = MakeMessages({"one", "two"});
  window->set_short_messages(messages);
  FocusShortMessages(window);
  PressKey(window, "x");
  const auto edits = RecordEdits(window);

  messages->set_row_data(0, "one");
  PressKey(window, kReturnKey);

  EXPECT_EQ(*edits, std::vector<std::string>{"short 0 one"});
}

TEST(SettingsViewUiTest, SeveralMessagesCanBeAddedOneAfterTheOther)
{
  auto window = MainWindow::create();
  std::vector<std::string> added;
  bool accept = true;
  window->on_add_message(
      [&](bool long_breaks, const slint::SharedString& text)
      {
        EXPECT_FALSE(long_breaks);
        added.push_back(ToStdString(text));
        return accept;
      });
  FocusShortMessages(window);

  PressKey(window, "a");
  PressKey(window, kReturnKey);
  PressKey(window, "b");
  PressKey(window, kReturnKey);
  PressKey(window, kReturnKey);
  EXPECT_EQ(added, (std::vector<std::string>{"a", "b"})) << "the field is empty after each one";

  // A message that is too long stays in the field, to be shortened.
  accept = false;
  PressKey(window, "c");
  PressKey(window, kReturnKey);
  accept = true;
  PressKey(window, "d");
  PressKey(window, kTabKey);
  RunChangeHandlers();
  EXPECT_EQ(added, (std::vector<std::string>{"a", "b", "c", "cd"}));
}

TEST(SettingsViewUiTest, RemovingAMessageMovesTheFocusToUndo)
{
  auto window = MainWindow::create();
  const auto messages = MakeMessages({"one", "two", "three"});
  window->set_short_messages(messages);
  std::vector<int> removed;
  window->on_remove_message(
      [&](bool long_breaks, int index)
      {
        EXPECT_FALSE(long_breaks);
        removed.push_back(index);
        messages->erase(static_cast<std::size_t>(index));
        window->set_short_messages_can_undo(true);
      });
  std::vector<bool> undone;
  window->on_undo_messages([&undone](bool long_breaks) { undone.push_back(long_breaks); });
  FocusShortMessages(window);

  PressKey(window, kTabKey);  // The first Remove button
  PressKey(window, kTabKey);  // The second message
  PressKey(window, kTabKey);  // Its Remove button
  PressKey(window, kSpaceKey);
  EXPECT_EQ(removed, std::vector<int>{1});

  PressKey(window, kSpaceKey);
  EXPECT_EQ(removed, std::vector<int>{1});
  EXPECT_EQ(undone, std::vector<bool>{false});
}

TEST(SettingsViewUiTest, TheLastMessageHasNoRemoveButtonToPress)
{
  auto window = MainWindow::create();
  window->set_short_messages(MakeMessages({"only"}));
  std::vector<std::string> added;
  window->on_add_message(
      [&](bool, const slint::SharedString& text)
      {
        added.push_back(ToStdString(text));
        return true;
      });
  FocusShortMessages(window);

  PressKey(window, kTabKey);
  PressKey(window, "z");
  PressKey(window, kReturnKey);

  EXPECT_EQ(added, std::vector<std::string>{"z"}) << "Tab goes on to the field for a new message";
}

TEST(SettingsViewUiTest, RestoreDefaultsNamesTheBreakType)
{
  auto window = MainWindow::create();
  std::vector<bool> restored;
  window->on_restore_messages([&restored](bool long_breaks) { restored.push_back(long_breaks); });
  ASSERT_TRUE(FocusShortIntervalField(window));
  PressKey(window, kTabKey);  // Length
  PressKey(window, kTabKey);  // Restore defaults
  PressKey(window, kSpaceKey);
  EXPECT_EQ(restored, std::vector<bool>{false});

  // Add a message, Long breaks, Every, Length, Restore defaults.
  for (int step = 0; step < 5; ++step)
  {
    PressKey(window, kTabKey);
  }
  PressKey(window, kSpaceKey);
  EXPECT_EQ(restored, (std::vector<bool>{false, true}));
}

TEST(SettingsViewUiTest, MessagesOfABreakTypeThatIsOffCannotBeEdited)
{
  auto window = MainWindow::create();
  const auto short_messages = MakeMessages({"short"});
  const auto long_messages = MakeMessages({"long"});
  window->set_short_messages(short_messages);
  window->set_long_messages(long_messages);
  window->set_short_enabled(false);
  window->set_current_tab(2);

  PressInEveryField(window, "9");

  EXPECT_EQ(ToStdString(*short_messages->row_data(0)), "short");
  EXPECT_NE(ToStdString(*long_messages->row_data(0)), "long");
}

std::shared_ptr<slint::VectorModel<CallApp>> MakeCallApps(const std::vector<std::string>& names)
{
  auto apps = std::make_shared<slint::VectorModel<CallApp>>();
  for (const std::string& name : names)
  {
    CallApp app{};
    app.name = slint::SharedString(name);
    apps->push_back(app);
  }
  return apps;
}

/// Presses Space in one field after the other until a switch in the list of apps was changed, or
/// until the walk comes around to the first switch, Short breaks, again.
/// @return The rows that were reported.
std::shared_ptr<std::vector<int>> WalkToTheCallApps(
    const slint::ComponentHandle<MainWindow>& window)
{
  auto toggled = std::make_shared<std::vector<int>>();
  window->on_call_app_toggled([toggled](int row) { toggled->push_back(row); });
  EXPECT_TRUE(FocusFirstSwitch(window));
  const bool short_enabled = window->get_short_enabled();
  for (int step = 0;
       step < kFieldCount && toggled->empty() && window->get_short_enabled() == short_enabled;
       ++step)
  {
    PressKey(window, kTabKey);
    PressKey(window, kSpaceKey);
  }
  return toggled;
}

TEST(SettingsViewUiTest, AnAppToIgnoreReportsItsRowAndFollowsTheList)
{
  auto window = MainWindow::create();
  const auto apps = MakeCallApps({"obs64.exe", "zoom.exe"});
  window->set_call_apps(apps);
  // The walk turns it on before it reaches the apps.
  window->set_notification_hold_during_calls(false);
  CallbackSpy settings_spy;

  const auto toggled = WalkToTheCallApps(window);
  EXPECT_EQ(*toggled, std::vector<int>{0});
  EXPECT_TRUE(apps->row_data(0)->ignored);

  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  PressKey(window, kTabKey);
  PressKey(window, kSpaceKey);
  EXPECT_EQ(*toggled, (std::vector<int>{0, 1}));
  EXPECT_TRUE(apps->row_data(1)->ignored);

  // C++ sets the row back when it cannot save the change. The switch has to show that.
  CallApp row = *apps->row_data(1);
  row.ignored = false;
  apps->set_row_data(1, row);
  PressKey(window, kSpaceKey);
  EXPECT_TRUE(apps->row_data(1)->ignored);
  EXPECT_EQ(settings_spy.count, 0) << "the list is saved through its own callback";
}

TEST(SettingsViewUiTest, AppsCannotBeIgnoredWhileCallsHoldNoBreaks)
{
  auto window = MainWindow::create();
  const auto apps = MakeCallApps({"obs64.exe"});
  window->set_call_apps(apps);

  // The walk turns holding breaks off before it reaches the app.
  EXPECT_TRUE(WalkToTheCallApps(window)->empty());

  EXPECT_FALSE(window->get_notification_hold_during_calls());
  EXPECT_FALSE(apps->row_data(0)->ignored);
}

/// Turns the sound on with the keyboard, which leaves the focus on its switch.
bool TurnSoundOn(const slint::ComponentHandle<MainWindow>& window)
{
  if (!FocusShortIntervalField(window))
  {
    return false;
  }
  for (int step = 0; step < kFieldCount && !window->get_sound_enabled(); ++step)
  {
    PressKey(window, kTabKey);
    PressKey(window, kSpaceKey);
  }
  return window->get_sound_enabled();
}

TEST(SettingsViewUiTest, SoundIsPlayedWhenItIsTurnedOnAndWhenOneIsChosen)
{
  auto window = MainWindow::create();
  window->set_sound_names(std::make_shared<slint::VectorModel<slint::SharedString>>(
      std::vector<slint::SharedString>{"One", "Two", "Three"}));
  CallbackSpy preview_spy;
  CallbackSpy settings_spy;
  window->on_preview_sound([&preview_spy]() { preview_spy(); });
  ASSERT_TRUE(TurnSoundOn(window));
  EXPECT_EQ(preview_spy.count, 1);

  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  PressKey(window, kTabKey);  // The choice of sounds.
  PressKey(window, kRightKey);
  EXPECT_EQ(window->get_sound_index(), 1);
  EXPECT_EQ(preview_spy.count, 2);
  EXPECT_EQ(settings_spy.count, 1);

  // Turning the sound off is quiet.
  PressKey(window, kBacktabKey);
  PressKey(window, kSpaceKey);
  EXPECT_FALSE(window->get_sound_enabled());
  EXPECT_EQ(preview_spy.count, 2);
}

TEST(SettingsViewUiTest, PreviewButtonShowsTheBreakScreen)
{
  auto window = MainWindow::create();
  CallbackSpy preview_spy;
  CallbackSpy settings_spy;
  // This presses Space on every control before the sound switch. The button is the last of them.
  ASSERT_TRUE(TurnSoundOn(window));
  window->on_preview_break([&preview_spy]() { preview_spy(); });
  window->on_settings_changed([&settings_spy]() { settings_spy(); });
  PressKey(window, kBacktabKey);
  PressKey(window, kSpaceKey);

  EXPECT_EQ(preview_spy.count, 1);
  EXPECT_EQ(settings_spy.count, 0);
}

TEST(SettingsViewUiTest, SoundCannotBeChosenWhileItIsOff)
{
  auto window = MainWindow::create();
  window->set_sound_names(std::make_shared<slint::VectorModel<slint::SharedString>>(
      std::vector<slint::SharedString>{"One", "Two", "Three"}));
  CallbackSpy preview_spy;
  window->on_preview_sound([&preview_spy]() { preview_spy(); });
  ASSERT_TRUE(FocusShortIntervalField(window));

  PressInEveryField(window, kRightKey);

  EXPECT_EQ(window->get_sound_index(), 0);
  EXPECT_EQ(preview_spy.count, 0);
}

}  // namespace
}  // namespace blinkbreak::ui_test
