// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_main_window.cpp
/// @brief UI tests for MainWindow Slint component.

#include <memory>
#include <string>
#include <vector>

#include <gmock/gmock.h>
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
/// @details Sets multiple properties (time strings, status, counts,
/// tracked time, and skipped counts) and verifies getters return identical values.
TEST(MainWindowUiTest, PropertiesRoundTrip)
{
  auto window = MainWindow::create();

  window->set_time_until_short("05:00");
  window->set_time_until_long("25:00");
  window->set_status_text("Running");
  window->set_today_breaks_taken(5);
  window->set_today_breaks_skipped(2);
  window->set_today_tracked_time("1 h 2 min");

  EXPECT_EQ(ToStdString(window->get_time_until_short()), "05:00");
  EXPECT_EQ(ToStdString(window->get_time_until_long()), "25:00");
  EXPECT_EQ(ToStdString(window->get_status_text()), "Running");
  EXPECT_EQ(window->get_today_breaks_taken(), 5);
  EXPECT_EQ(window->get_today_breaks_skipped(), 2);
  EXPECT_EQ(ToStdString(window->get_today_tracked_time()), "1 h 2 min");
}

/// @test The countdown leads to the next break, and shows what is left of a break during one.
TEST(MainWindowUiTest, CountdownLeadsToTheNextBreak)
{
  auto window = MainWindow::create();
  window->set_time_until_short("05:00");
  window->set_time_until_long("25:00");
  window->set_long_break_wait("25 min");

  EXPECT_EQ(ToStdString(window->get_countdown()), "05:00");
  EXPECT_EQ(ToStdString(window->get_cycle_title()), "This cycle");
  EXPECT_EQ(ToStdString(window->get_cycle_note()), "Long break in 25 min");

  window->set_next_break_long(true);
  EXPECT_EQ(ToStdString(window->get_countdown()), "25:00");

  window->set_break_time_left("00:12");
  EXPECT_EQ(ToStdString(window->get_countdown()), "00:12");
}

/// @test The card says which break type is off. Without long breaks there is no cycle.
TEST(MainWindowUiTest, CardSaysWhenABreakTypeIsOff)
{
  auto window = MainWindow::create();

  window->set_short_breaks_off(true);
  EXPECT_EQ(ToStdString(window->get_cycle_title()), "This cycle");
  EXPECT_EQ(ToStdString(window->get_cycle_note()), "Short breaks are off");

  window->set_short_breaks_off(false);
  window->set_long_breaks_off(true);
  EXPECT_EQ(ToStdString(window->get_cycle_title()), "Next breaks");
  EXPECT_EQ(ToStdString(window->get_cycle_note()), "Long breaks are off");
}

/// @test With both break types off there is nothing to count down to, and no break to start.
TEST(MainWindowUiTest, NoCountdownWhenAllBreaksAreOff)
{
  auto window = MainWindow::create();
  window->set_can_break_now(true);
  window->set_short_breaks_off(true);
  window->set_long_breaks_off(true);

  EXPECT_EQ(ToStdString(window->get_countdown()), "--:--");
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

/// Two days for the Statistics tab's charts, the second of them today.
std::shared_ptr<slint::VectorModel<ui_test_main_window::StatisticsColumn>> TwoStatisticsDays()
{
  auto columns = std::make_shared<slint::VectorModel<ui_test_main_window::StatisticsColumn>>();
  ui_test_main_window::StatisticsColumn yesterday{};
  yesterday.breaks_detail = "Yesterday: 3 breaks taken, 0 skipped";
  yesterday.time_detail = "Yesterday: 1 h tracked";
  ui_test_main_window::StatisticsColumn today{};
  today.breaks_detail = "Today: 1 break taken, 0 skipped";
  today.time_detail = "Today: 20 min tracked";
  columns->push_back(yesterday);
  columns->push_back(today);
  return columns;
}

/// @test Without a pointer over the charts, the lines under them give the current column.
TEST(MainWindowUiTest, StatisticsDetailShowsTheCurrentColumn)
{
  auto window = MainWindow::create();
  window->set_statistics_columns(TwoStatisticsDays());
  ui_test_main_window::StatisticsSummary summary{};
  summary.current_column = 1;
  window->set_statistics_summary(summary);

  EXPECT_EQ(ToStdString(window->get_statistics_breaks_detail()), "Today: 1 break taken, 0 skipped");
  EXPECT_EQ(ToStdString(window->get_statistics_time_detail()), "Today: 20 min tracked");
}

/// @test A period without today shows a hint under the charts instead.
TEST(MainWindowUiTest, StatisticsDetailWithoutACurrentColumnIsAHint)
{
  auto window = MainWindow::create();
  window->set_statistics_columns(TwoStatisticsDays());
  ui_test_main_window::StatisticsSummary summary{};
  summary.current_column = -1;
  window->set_statistics_summary(summary);
  EXPECT_EQ(ToStdString(window->get_statistics_breaks_detail()), "Point at a day for its numbers");

  summary.period = 2;
  window->set_statistics_summary(summary);
  EXPECT_EQ(ToStdString(window->get_statistics_time_detail()),
            "Point at a month for its numbers, click it to open it");
}

/// @test The line under the year calendar gives today's numbers while no day is pointed at.
TEST(MainWindowUiTest, StatisticsCalendarDetailShowsToday)
{
  auto window = MainWindow::create();
  auto days = std::make_shared<slint::VectorModel<ui_test_main_window::StatisticsCalendarDay>>();
  for (int i = 0; i < 7; ++i)
  {
    ui_test_main_window::StatisticsCalendarDay day{};
    day.in_year = true;
    day.detail = slint::SharedString("day " + std::to_string(i));
    days->push_back(day);
  }
  window->set_statistics_calendar_days(days);
  ui_test_main_window::StatisticsSummary summary{};
  summary.period = 2;
  summary.calendar_today = -1;
  window->set_statistics_summary(summary);
  EXPECT_EQ(ToStdString(window->get_statistics_calendar_detail()),
            "Point at a day for its numbers, click it for its week");

  summary.calendar_today = 4;
  window->set_statistics_summary(summary);
  EXPECT_EQ(ToStdString(window->get_statistics_calendar_detail()), "day 4");
}

constexpr float kStatisticsWindowHeight = 900;
/// Where the scans start: a click above this lands on a tab header and changes the tab.
constexpr float kBelowTheTabs = 60;

/// A window showing the Statistics tab with @p columns and @p summary, 560 x 900.
slint::ComponentHandle<MainWindow> StatisticsWindow(
    const std::shared_ptr<slint::VectorModel<ui_test_main_window::StatisticsColumn>>& columns,
    ui_test_main_window::StatisticsSummary summary)
{
  auto window = MainWindow::create();
  window->window().set_size(slint::LogicalSize({560, kStatisticsWindowHeight}));
  window->set_current_tab(1);
  summary.breaks_axis_max = 4;
  summary.breaks_axis_step = 1;
  summary.time_axis_max = 60;
  summary.time_axis_step = 15;
  window->set_statistics_summary(summary);
  window->set_statistics_columns(columns);
  return window;
}

void MovePointer(const slint::ComponentHandle<MainWindow>& window, float x, float y)
{
  window->window().dispatch_pointer_move_event(slint::LogicalPosition({x, y}));
}

void Click(const slint::ComponentHandle<MainWindow>& window, float x, float y)
{
  MovePointer(window, x, y);
  window->window().dispatch_pointer_press_event(slint::LogicalPosition({x, y}),
                                                slint::PointerEventButton::Left);
  window->window().dispatch_pointer_release_event(slint::LogicalPosition({x, y}),
                                                  slint::PointerEventButton::Left);
}

/// The first y from @p from down at which the pointer at @p x makes @p reached true, or -1.
template <typename Reached>
float ScanDown(float from, Reached reached)
{
  for (float y = from; y < kStatisticsWindowHeight; y += 2)
  {
    if (reached(y))
    {
      return y;
    }
  }
  return -1;
}

/// @test Pointing at a column of either chart shows that column under both charts.
TEST(MainWindowUiTest, StatisticsPointerShowsTheColumnUnderBothCharts)
{
  ui_test_main_window::StatisticsSummary summary{};
  summary.current_column = 1;
  summary.taken = 4;
  summary.tracked_minutes = 80;
  auto window = StatisticsWindow(TwoStatisticsDays(), summary);
  const auto breaks_detail = [&] { return ToStdString(window->get_statistics_breaks_detail()); };
  const auto time_detail = [&] { return ToStdString(window->get_statistics_time_detail()); };
  // The left half of the charts is the first of the two columns.
  const float x = 150;

  const float breaks_chart = ScanDown(kBelowTheTabs,
                                      [&](float y)
                                      {
                                        MovePointer(window, x, y);
                                        return breaks_detail() != "Today: 1 break taken, 0 skipped";
                                      });
  ASSERT_GE(breaks_chart, 0) << "no column under the pointer";
  EXPECT_EQ(breaks_detail(), "Yesterday: 3 breaks taken, 0 skipped");
  EXPECT_EQ(time_detail(), "Yesterday: 1 h tracked");

  window->window().dispatch_pointer_exit_event();
  EXPECT_EQ(breaks_detail(), "Today: 1 break taken, 0 skipped");

  // Below the breaks chart, then on the time chart.
  const float gap = ScanDown(breaks_chart,
                             [&](float y)
                             {
                               MovePointer(window, x, y);
                               return breaks_detail() == "Today: 1 break taken, 0 skipped";
                             });
  ASSERT_GE(gap, 0);
  const float time_chart = ScanDown(gap,
                                    [&](float y)
                                    {
                                      MovePointer(window, x, y);
                                      return breaks_detail() != "Today: 1 break taken, 0 skipped";
                                    });
  ASSERT_GE(time_chart, 0) << "the time chart does not show the column under the pointer";
  EXPECT_EQ(time_detail(), "Yesterday: 1 h tracked");
  EXPECT_EQ(breaks_detail(), "Yesterday: 3 breaks taken, 0 skipped");
}

/// @test The dates under a week's columns take room of their own, not some of the plot's.
TEST(MainWindowUiTest, StatisticsDatesDoNotShrinkTheChart)
{
  ui_test_main_window::StatisticsSummary summary{};
  summary.current_column = 1;
  auto columns = TwoStatisticsDays();
  auto window = StatisticsWindow(columns, summary);
  // Pointed at, the left of the two columns shows its numbers instead of today's.
  const auto scan_until = [&](float from, bool on_column)
  {
    return ScanDown(from,
                    [&](float y)
                    {
                      MovePointer(window, 150, y);
                      return (ToStdString(window->get_statistics_breaks_detail()) !=
                              "Today: 1 break taken, 0 skipped") == on_column;
                    });
  };
  struct Edges
  {
    float top;
    float bottom;
    float next_top;
  };
  const auto find_edges = [&]
  {
    const float top = scan_until(kBelowTheTabs, true);
    const float bottom = scan_until(top, false);
    return Edges{.top = top, .bottom = bottom, .next_top = scan_until(bottom, true)};
  };

  const Edges without_dates = find_edges();
  ASSERT_GE(without_dates.top, 0);
  ASSERT_GE(without_dates.next_top, 0);

  for (int i = 0; i < 2; ++i)
  {
    auto column = *columns->row_data(i);
    column.label = i == 0 ? "Mon" : "Tue";
    column.date = i == 0 ? "14 Dec" : "15 Dec";
    columns->set_row_data(i, column);
  }
  const Edges with_dates = find_edges();

  EXPECT_EQ(with_dates.top, without_dates.top);
  EXPECT_EQ(with_dates.bottom, without_dates.bottom);
  EXPECT_GT(with_dates.next_top, without_dates.next_top);
}

/// @test A click on a column of a month or a year opens it; a week's columns open nothing.
TEST(MainWindowUiTest, StatisticsColumnClickOpensIt)
{
  ui_test_main_window::StatisticsSummary summary{};
  summary.period = 1;
  summary.current_column = 1;
  auto window = StatisticsWindow(TwoStatisticsDays(), summary);
  std::vector<int> opened;
  window->on_statistics_open_column([&](int index) { opened.push_back(index); });

  const float y = ScanDown(kBelowTheTabs,
                           [&](float at)
                           {
                             Click(window, 150, at);
                             return !opened.empty();
                           });
  ASSERT_GE(y, 0) << "no column took the click";
  EXPECT_EQ(opened.front(), 0);
  Click(window, 450, y);
  EXPECT_EQ(opened.back(), 1);

  summary.period = 0;
  window->set_statistics_summary(summary);
  opened.clear();
  Click(window, 150, y);
  EXPECT_TRUE(opened.empty());
}

/// @test A click on the year calendar gives the day: down a row is the next day, right a column
/// the next week. Days after today take no click.
TEST(MainWindowUiTest, StatisticsCalendarClickGivesTheDay)
{
  ui_test_main_window::StatisticsSummary summary{};
  summary.period = 2;
  summary.current_column = -1;
  summary.calendar_weeks = 3;
  summary.calendar_today = -1;
  auto window = StatisticsWindow(TwoStatisticsDays(), summary);
  auto days = std::make_shared<slint::VectorModel<ui_test_main_window::StatisticsCalendarDay>>();
  for (int i = 0; i < 21; ++i)
  {
    ui_test_main_window::StatisticsCalendarDay day{};
    day.in_year = true;
    day.future = i == 8;
    days->push_back(day);
  }
  window->set_statistics_calendar_days(days);
  std::vector<int> opened;
  window->on_statistics_open_calendar_day([&](int index) { opened.push_back(index); });

  // The first calendar column starts 30 px into the card, which starts 33 px into the tab, and
  // left of the charts' columns, which a click would open.
  const float x = 70;
  const float y = ScanDown(kBelowTheTabs,
                           [&](float at)
                           {
                             Click(window, x, at);
                             return !opened.empty();
                           });
  ASSERT_GE(y, 0) << "no day took the click";
  ASSERT_EQ(opened.front(), 0);

  // Three weeks leave the cells at their largest, 16 px apart.
  Click(window, x, y + 16);
  EXPECT_EQ(opened.back(), 1);
  Click(window, x + 16, y);
  EXPECT_EQ(opened.back(), 7);
  opened.clear();
  Click(window, x + 16, y + 16);
  EXPECT_TRUE(opened.empty()) << "day 8 is after today";
}

/// @test Clear history asks first: only the second button deletes the history.
TEST(MainWindowUiTest, StatisticsClearHistoryNeedsASecondButton)
{
  auto window = MainWindow::create();
  CallbackSpy clear_spy;
  window->on_statistics_clear_history([&clear_spy]() { clear_spy(); });
  EXPECT_FALSE(window->get_statistics_confirming_clear());

  window->invoke_statistics_request_clear();
  EXPECT_TRUE(window->get_statistics_confirming_clear());
  EXPECT_EQ(clear_spy.count, 0);

  window->invoke_statistics_confirm_clear();
  EXPECT_FALSE(window->get_statistics_confirming_clear());
  EXPECT_EQ(clear_spy.count, 1);
}

/// @test Cancel keeps the history.
TEST(MainWindowUiTest, StatisticsClearHistoryCanBeCancelled)
{
  auto window = MainWindow::create();
  CallbackSpy clear_spy;
  window->on_statistics_clear_history([&clear_spy]() { clear_spy(); });

  window->invoke_statistics_request_clear();
  window->invoke_statistics_cancel_clear();

  EXPECT_FALSE(window->get_statistics_confirming_clear());
  EXPECT_EQ(clear_spy.count, 0);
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

/// @test The About section's links are a web page and a mail address.
TEST(MainWindowUiTest, AboutLinksPointAtTheProjectAndTheMailAddress)
{
  auto window = MainWindow::create();

  EXPECT_EQ(ToStdString(window->get_source_url()), "https://github.com/nurgalive/blinkbreak");
  EXPECT_EQ(ToStdString(window->get_contact_url()), "mailto:blinkbreak@nurgalive.com");
}

/// @test The About section shows the notices the GPL asks for: copyright, no warranty and the
/// license.
TEST(MainWindowUiTest, AboutSectionHasTheLegalNotices)
{
  auto window = MainWindow::create();

  const auto legal = ToStdString(window->get_legal_text());
  EXPECT_THAT(legal, ::testing::HasSubstr("nurgalive"));
  EXPECT_THAT(legal, ::testing::HasSubstr("without any warranty"));
  EXPECT_EQ(ToStdString(window->get_license_url()), "https://www.gnu.org/licenses/gpl-3.0.html");
  EXPECT_EQ(ToStdString(window->get_slint_url()), "https://slint.dev");
}

/// @test Verifies the About section's logo image is loaded.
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

/// @test While statistics are off, the tab shows no charts that could be clicked.
TEST(MainWindowUiTest, StatisticsThatAreOffHaveNoCharts)
{
  ui_test_main_window::StatisticsSummary summary{};
  summary.period = 1;
  summary.current_column = 1;
  auto window = StatisticsWindow(TwoStatisticsDays(), summary);
  int opened = 0;
  window->on_statistics_open_column([&opened](int) { ++opened; });
  const auto click_down_the_window = [&]
  {
    for (float y = kBelowTheTabs; y < kStatisticsWindowHeight; y += 10)
    {
      Click(window, 200, y);
    }
  };
  click_down_the_window();
  ASSERT_GT(opened, 0);

  opened = 0;
  window->set_statistics_off(true);
  click_down_the_window();
  EXPECT_EQ(opened, 0);
}

constexpr float kSmallestWidth = 640;
constexpr float kSmallestHeight = 520;

/// @test The buttons fit into the smallest window: a click finds each one, down to its last row.
TEST(MainWindowUiTest, TimerButtonsFitIntoTheSmallestWindow)
{
  auto window = MainWindow::create();
  window->window().set_size(slint::LogicalSize({kSmallestWidth, kSmallestHeight}));
  window->set_is_running(true);
  window->set_can_break_now(true);
  int breaks = 0;
  int postponed = 0;
  int pauses = 0;
  window->on_break_now_clicked([&breaks]() { ++breaks; });
  window->on_postpone_clicked([&postponed]() { ++postponed; });
  window->on_pause_clicked([&pauses]() { ++pauses; });

  // Down the middle of the two smaller buttons; Break now is above both.
  for (const float x : {kSmallestWidth - 32 - 176, kSmallestWidth - 32 - 56})
  {
    for (float y = kBelowTheTabs; y < kSmallestHeight; y += 2)
    {
      Click(window, x, y);
    }
  }

  EXPECT_EQ(breaks, 2 * 48 / 2);
  EXPECT_EQ(postponed, 44 / 2);
  EXPECT_EQ(pauses, 44 / 2);
}

/// @test Without snoozing, the button that postpones the break is gone and Pause takes its place.
TEST(MainWindowUiTest, PostponeButtonIsGoneWhenItIsNotAllowed)
{
  auto window = MainWindow::create();
  window->window().set_size(slint::LogicalSize({kSmallestWidth, kSmallestHeight}));
  window->set_is_running(true);
  window->set_can_break_now(true);
  window->set_postpone_allowed(false);
  int postponed = 0;
  int pauses = 0;
  window->on_postpone_clicked([&postponed]() { ++postponed; });
  window->on_pause_clicked([&pauses]() { ++pauses; });

  ScanDown(kBelowTheTabs,
           [&](float y)
           {
             Click(window, kSmallestWidth - 32 - 176, y);
             return pauses > 0;
           });

  EXPECT_EQ(postponed, 0);
  EXPECT_EQ(pauses, 1);
}

/// @test The header opens the page that is clicked: two tabs on the left, the settings on the
/// right.
TEST(MainWindowUiTest, HeaderOpensThePages)
{
  constexpr float kHeaderY = 24;
  auto window = MainWindow::create();
  window->window().set_size(slint::LogicalSize({kSmallestWidth, kSmallestHeight}));

  Click(window, kSmallestWidth - 42, kHeaderY);
  EXPECT_EQ(window->get_current_tab(), 2);
  Click(window, 125, kHeaderY);
  EXPECT_EQ(window->get_current_tab(), 1);
  Click(window, 50, kHeaderY);
  EXPECT_EQ(window->get_current_tab(), 0);
}

/// @test The header is reached with Tab, and the arrow keys then open the page next to this one.
TEST(MainWindowUiTest, ArrowKeysMoveThroughThePages)
{
  auto window = MainWindow::create();
  const auto press = [&window](const char* key)
  {
    window->window().dispatch_key_press_event(key);
    window->window().dispatch_key_release_event(key);
  };
  const char* const left = "\xEF\x9C\x82";   // U+F702, Slint's Key.LeftArrow
  const char* const right = "\xEF\x9C\x83";  // U+F703, Slint's Key.RightArrow

  press("\t");
  press(right);
  EXPECT_EQ(window->get_current_tab(), 1);
  press(right);
  press(right);
  EXPECT_EQ(window->get_current_tab(), 2);
  press(left);
  EXPECT_EQ(window->get_current_tab(), 1);
}

}  // namespace
}  // namespace blinkbreak::ui_test
