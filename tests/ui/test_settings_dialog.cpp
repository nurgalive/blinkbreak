/// @file test_settings_dialog.cpp
/// @brief UI tests for embedded settings properties on MainWindow.

#include <slint-platform.h>

#include <array>
#include <string>

#include <gtest/gtest.h>

#include "main_window.h"
#include "ui_test_utils.hpp"

namespace blinkbreak::ui_test
{
namespace
{
using ui_test_main_window::MainWindow;

constexpr const char* kTabKey = "\t";
constexpr const char* kReturnKey = "\n";
constexpr const char* kSpaceKey = " ";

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
  window->set_current_tab(1);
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

/// Reads every settings switch, in the order of the settings tab.
std::array<bool, 12> ReadSwitches(const slint::ComponentHandle<MainWindow>& window)
{
  return {window->get_overlay_all_monitors(),
          window->get_overlay_opaque(),
          window->get_settings_theme_follow_system(),
          window->get_settings_theme_dark_mode(),
          window->get_notification_enabled(),
          window->get_notification_respect_dnd(),
          window->get_notification_respect_fullscreen(),
          window->get_idle_enabled(),
          window->get_idle_pause_on_idle(),
          window->get_idle_show_timer(),
          window->get_idle_reset_short_on_idle(),
          window->get_idle_reset_long_on_idle()};
}

int CountDifferences(const std::array<bool, 12>& before, const std::array<bool, 12>& after)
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
  EXPECT_EQ(ToStdString(window->get_long_duration_seconds()), "300");
  EXPECT_EQ(ToStdString(window->get_snooze_duration_minutes()), "5");
  EXPECT_EQ(ToStdString(window->get_validation_error()), "");
  EXPECT_FALSE(window->get_has_validation_error());
}

TEST(SettingsViewUiTest, ValuesRoundTrip)
{
  auto window = MainWindow::create();

  window->set_short_interval_minutes("15");
  window->set_short_duration_seconds("30");
  window->set_long_interval_minutes("90");
  window->set_long_duration_seconds("600");
  window->set_snooze_duration_minutes("7");

  EXPECT_EQ(ToStdString(window->get_short_interval_minutes()), "15");
  EXPECT_EQ(ToStdString(window->get_short_duration_seconds()), "30");
  EXPECT_EQ(ToStdString(window->get_long_interval_minutes()), "90");
  EXPECT_EQ(ToStdString(window->get_long_duration_seconds()), "600");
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

  window->set_notification_enabled(false);
  window->set_notification_warning_seconds("60");
  window->set_notification_respect_dnd(false);
  window->set_notification_respect_fullscreen(true);

  EXPECT_FALSE(window->get_notification_enabled());
  EXPECT_EQ(ToStdString(window->get_notification_warning_seconds()), "60");
  EXPECT_FALSE(window->get_notification_respect_dnd());
  EXPECT_TRUE(window->get_notification_respect_fullscreen());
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

  window->set_short_interval_minutes("1");
  window->set_short_duration_seconds("4");
  window->set_long_interval_minutes("2");
  window->set_long_duration_seconds("8");
  window->set_snooze_duration_minutes("1");
  window->set_overlay_all_monitors(false);
  window->set_overlay_opaque(true);
  window->set_settings_theme_follow_system(false);
  window->set_settings_theme_dark_mode(true);
  window->set_notification_enabled(false);
  window->set_notification_warning_seconds("10");
  window->set_notification_respect_dnd(false);
  window->set_notification_respect_fullscreen(true);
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

  ASSERT_TRUE(FocusShortIntervalField(window));
  const auto initial = ReadSwitches(window);

  // Walk the focus chain and press Space on each field. A switch must report the change at once;
  // a number field only gets a space typed into it.
  int toggled_switches = 0;
  for (int step = 0; step < 40 && toggled_switches < 12; ++step)
  {
    PressKey(window, kTabKey);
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

  // The dark-theme switch is enabled once Follow system theme is off, so all 12 were reached.
  EXPECT_EQ(toggled_switches, 12);
  EXPECT_EQ(CountDifferences(initial, ReadSwitches(window)), 12);
}

}  // namespace
}  // namespace blinkbreak::ui_test
