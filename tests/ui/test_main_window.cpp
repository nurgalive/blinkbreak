/// @file test_main_window.cpp
/// @brief UI tests for MainWindow Slint component.

#include <memory>

#include <gtest/gtest.h>

#include "main_window.h"
#include "ui_test_utils.hpp"

namespace blinkbreak::ui_test
{
namespace
{
using ui_test_main_window::MainWindow;

/// @test Verifies the computed Start/Pause label reflects the running state.
/// @details Ensures the `start-button-label` binding flips between "Start" and
/// "Pause" when `is-running` is toggled, without requiring the event loop.
TEST(MainWindowUiTest, StartButtonLabelReflectsRunningState)
{
  auto window = MainWindow::create();

  window->set_is_running(false);
  EXPECT_EQ(ToStdString(window->get_start_button_label()), "Start");

  window->set_is_running(true);
  EXPECT_EQ(ToStdString(window->get_start_button_label()), "Pause");
}

/// @test Verifies the start callback is invoked.
/// @details Confirms that `start-clicked` triggers the bound C++ handler and
/// increments the callback spy exactly once.
TEST(MainWindowUiTest, StartClickedInvokesCallback)
{
  auto window = MainWindow::create();

  CallbackSpy start_spy;
  window->on_start_clicked([&start_spy]() { start_spy(); });

  window->set_is_running(false);
  window->invoke_start_clicked();

  EXPECT_EQ(start_spy.count, 1);
}

/// @test Verifies the pause callback is invoked.
/// @details Confirms that `pause-clicked` triggers the bound C++ handler and
/// increments the callback spy exactly once.
TEST(MainWindowUiTest, PauseClickedInvokesCallback)
{
  auto window = MainWindow::create();

  CallbackSpy pause_spy;
  window->on_pause_clicked([&pause_spy]() { pause_spy(); });

  window->set_is_running(true);
  window->invoke_pause_clicked();

  EXPECT_EQ(pause_spy.count, 1);
}

/// @test Verifies property round-trips for main window state.
/// @details Sets multiple properties (time strings, status, progress, counts,
/// tracked time, and skipped counts) and verifies getters return identical values.
TEST(MainWindowUiTest, PropertiesRoundTrip)
{
  auto window = MainWindow::create();

  window->set_time_until_short("05:00");
  window->set_time_until_long("25:00");
  window->set_status_text("Running");
  window->set_short_progress(0.25f);
  window->set_long_progress(0.5f);
  window->set_today_breaks_taken(5);
  window->set_today_breaks_skipped(2);
  window->set_today_tracked_time("01:02:03");

  EXPECT_EQ(ToStdString(window->get_time_until_short()), "05:00");
  EXPECT_EQ(ToStdString(window->get_time_until_long()), "25:00");
  EXPECT_EQ(ToStdString(window->get_status_text()), "Running");
  EXPECT_FLOAT_EQ(window->get_short_progress(), 0.25f);
  EXPECT_FLOAT_EQ(window->get_long_progress(), 0.5f);
  EXPECT_EQ(window->get_today_breaks_taken(), 5);
  EXPECT_EQ(window->get_today_breaks_skipped(), 2);
  EXPECT_EQ(ToStdString(window->get_today_tracked_time()), "01:02:03");
}

/// @test A break type that is off shows that instead of a countdown.
TEST(MainWindowUiTest, CountdownTextSaysWhenABreakTypeIsOff)
{
  auto window = MainWindow::create();
  window->set_time_until_short("05:00");
  window->set_time_until_long("25:00");

  EXPECT_EQ(ToStdString(window->get_short_countdown_text()), "Short break in 05:00");
  EXPECT_EQ(ToStdString(window->get_long_countdown_text()), "Long break in 25:00");

  window->set_short_breaks_off(true);
  EXPECT_EQ(ToStdString(window->get_short_countdown_text()), "Short breaks are off");
  EXPECT_EQ(ToStdString(window->get_long_countdown_text()), "Long break in 25:00");

  window->set_long_breaks_off(true);
  EXPECT_EQ(ToStdString(window->get_long_countdown_text()), "Long breaks are off");
}

/// @test The ring counts down to the next break, and the line under it names the other one.
TEST(MainWindowUiTest, RingCountsDownToTheNextBreak)
{
  auto window = MainWindow::create();
  window->set_time_until_short("05:00");
  window->set_time_until_long("25:00");
  window->set_short_progress(0.5f);
  window->set_long_progress(0.1f);

  EXPECT_EQ(ToStdString(window->get_ring_time()), "05:00");
  EXPECT_EQ(ToStdString(window->get_ring_caption()), "until the short break");
  EXPECT_FLOAT_EQ(window->get_ring_progress(), 0.5f);
  EXPECT_EQ(ToStdString(window->get_other_countdown_text()), "Long break in 25:00");

  window->set_next_break_long(true);
  EXPECT_EQ(ToStdString(window->get_ring_time()), "25:00");
  EXPECT_EQ(ToStdString(window->get_ring_caption()), "until the long break");
  EXPECT_FLOAT_EQ(window->get_ring_progress(), 0.1f);
  EXPECT_EQ(ToStdString(window->get_other_countdown_text()), "Short break in 05:00");
}

/// @test With short breaks off the ring shows the long break, and the line says short ones are off.
TEST(MainWindowUiTest, RingShowsTheLongBreakWhenShortBreaksAreOff)
{
  auto window = MainWindow::create();
  window->set_time_until_long("25:00");
  window->set_short_breaks_off(true);
  window->set_next_break_long(true);

  EXPECT_EQ(ToStdString(window->get_ring_time()), "25:00");
  EXPECT_EQ(ToStdString(window->get_other_countdown_text()), "Short breaks are off");
}

/// @test With both break types off there is nothing to count down to, and no break to start.
TEST(MainWindowUiTest, RingSaysWhenAllBreaksAreOff)
{
  auto window = MainWindow::create();
  window->set_short_progress(0.5f);
  window->set_can_break_now(true);
  window->set_short_breaks_off(true);
  window->set_long_breaks_off(true);

  EXPECT_EQ(ToStdString(window->get_ring_time()), "--:--");
  EXPECT_EQ(ToStdString(window->get_ring_caption()), "Breaks are off");
  EXPECT_FLOAT_EQ(window->get_ring_progress(), 0.0f);
  EXPECT_EQ(ToStdString(window->get_other_countdown_text()), "");
  EXPECT_FALSE(window->get_break_now_enabled());
}

/// @test Break now is available only when the app says a break can start, and reports a press.
TEST(MainWindowUiTest, BreakNowFollowsCanBreakNow)
{
  auto window = MainWindow::create();
  CallbackSpy break_now_spy;
  window->on_break_now_clicked([&break_now_spy]() { break_now_spy(); });

  EXPECT_FALSE(window->get_break_now_enabled());

  window->set_can_break_now(true);
  EXPECT_TRUE(window->get_break_now_enabled());

  window->invoke_break_now_clicked();
  EXPECT_EQ(break_now_spy.count, 1);
}

/// @test The Statistics tab shows the week or the month.
TEST(MainWindowUiTest, StatisticsPeriodPicksTheWeekOrTheMonth)
{
  auto window = MainWindow::create();
  ui_test_main_window::PeriodSummary week;
  week.taken = 12;
  week.tracked = "3 h";
  ui_test_main_window::PeriodSummary month;
  month.taken = 40;
  month.tracked = "20 h";
  window->set_statistics_week_summary(week);
  window->set_statistics_month_summary(month);

  EXPECT_EQ(window->get_statistics_period(), 0);
  EXPECT_EQ(window->get_statistics_summary().taken, 12);

  window->set_statistics_period(1);
  EXPECT_EQ(window->get_statistics_summary().taken, 40);
  EXPECT_EQ(ToStdString(window->get_statistics_summary().tracked), "20 h");
}

/// @test Without a pointer over the chart, the line under it gives today's numbers.
TEST(MainWindowUiTest, StatisticsDetailShowsTheLastDay)
{
  auto window = MainWindow::create();
  EXPECT_EQ(ToStdString(window->get_statistics_detail()), "");

  auto days = std::make_shared<slint::VectorModel<ui_test_main_window::StatisticsDay>>();
  ui_test_main_window::StatisticsDay yesterday;
  yesterday.detail = "Yesterday: 3 breaks taken, 0 skipped, 1 h tracked";
  ui_test_main_window::StatisticsDay today;
  today.detail = "Today: 1 break taken, 0 skipped, 20 min tracked";
  days->push_back(yesterday);
  days->push_back(today);
  window->set_statistics_week_days(days);

  EXPECT_EQ(ToStdString(window->get_statistics_detail()),
            "Today: 1 break taken, 0 skipped, 20 min tracked");
}

/// @test Verifies theme properties round-trip on the main window.
TEST(MainWindowUiTest, ThemePropertiesRoundTrip)
{
  auto window = MainWindow::create();

  EXPECT_TRUE(window->get_theme_follow_system());
  EXPECT_FALSE(window->get_theme_dark_mode());
  EXPECT_FALSE(window->get_dark_theme_enabled());

  window->set_theme_follow_system(false);
  window->set_theme_dark_mode(true);

  EXPECT_FALSE(window->get_theme_follow_system());
  EXPECT_TRUE(window->get_theme_dark_mode());
  EXPECT_TRUE(window->get_dark_theme_enabled());

  window->set_theme_follow_system(true);
  EXPECT_FALSE(window->get_dark_theme_enabled());
}

/// @test The version line puts the version, the commit and the build date together.
TEST(MainWindowUiTest, VersionTextHasTheVersionCommitAndBuildDate)
{
  auto window = MainWindow::create();
  window->set_app_version("0.1.0");
  window->set_build_commit("586b3db");
  window->set_build_date("2026-12-15");

  EXPECT_EQ(ToStdString(window->get_version_text()), "Version 0.1.0 (586b3db, built 2026-12-15)");
}

/// @test The About tab's links are a web page and a mail address.
TEST(MainWindowUiTest, AboutLinksPointAtTheProjectAndTheMailAddress)
{
  auto window = MainWindow::create();

  EXPECT_EQ(ToStdString(window->get_source_url()), "https://github.com/nurgalive/blinkbreak");
  EXPECT_EQ(ToStdString(window->get_contact_url()), "mailto:blinkbreak@nurgalive.com");
}

/// @test Verifies the About tab logo image is loaded.
/// @details Confirms `about-logo` resolves to a non-empty image so the SVG
/// resource is embedded and decodable.
TEST(MainWindowUiTest, AboutLogoImageIsLoaded)
{
  auto window = MainWindow::create();

  const auto logo = window->get_about_logo();
  const auto size = logo.size();

  EXPECT_GT(size.width, 0);
  EXPECT_GT(size.height, 0);
}

}  // namespace
}  // namespace blinkbreak::ui_test
