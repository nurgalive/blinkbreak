// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_usage_report.cpp
/// @brief Unit tests for the Statistics tab's report.

#include <chrono>
#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include "core/usage_report.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;
using std::chrono::year_month_day;

/// UTF-8 for "–".
const std::string kDash = "\xE2\x80\x93";

constexpr year_month_day Date(int year, unsigned month, unsigned day)
{
  return year_month_day{std::chrono::year{year}, std::chrono::month{month}, std::chrono::day{day}};
}

// A Tuesday: its week runs from Monday 14 to Sunday 20 December.
constexpr year_month_day kToday = Date(2026, 12, 15);

year_month_day DaysAgo(int days)
{
  return year_month_day{std::chrono::sys_days{kToday} - std::chrono::days{days}};
}

void AddBreaks(UsageHistory& history, year_month_day date, int taken, int skipped = 0)
{
  for (int i = 0; i < taken; ++i)
  {
    history.RecordBreak(date, BreakType::kShort, true);
  }
  for (int i = 0; i < skipped; ++i)
  {
    history.RecordBreak(date, BreakType::kShort, false);
  }
}

// --- Formats and scales ---

TEST(UsageReportTest, TrackedTimeIsInHoursAndMinutes)
{
  EXPECT_EQ(FormatTrackedTime(0), "0 min");
  EXPECT_EQ(FormatTrackedTime(59), "0 min");
  EXPECT_EQ(FormatTrackedTime(std::int64_t{45} * 60), "45 min");
  EXPECT_EQ(FormatTrackedTime(std::int64_t{5} * 3600), "5 h");
  EXPECT_EQ(FormatTrackedTime((std::int64_t{5} * 3600) + (32 * 60) + 59), "5 h 32 min");
  EXPECT_EQ(FormatTrackedTime((std::int64_t{99} * 3600) + (59 * 60)), "99 h 59 min");
  EXPECT_EQ(FormatTrackedTime(-10), "0 min");
}

TEST(UsageReportTest, TrackedTimeFromAHundredHoursOnIsInHours)
{
  EXPECT_EQ(FormatTrackedTime(std::int64_t{100} * 3600), "100 h");
  EXPECT_EQ(FormatTrackedTime((std::int64_t{120} * 3600) + (5 * 60)), "120 h");
}

TEST(UsageReportTest, ChartAxisNeverEndsBelowFour)
{
  EXPECT_EQ(NiceChartAxis(0), (ChartAxis{.max = 4, .step = 1}));
  EXPECT_EQ(NiceChartAxis(3), (ChartAxis{.max = 4, .step = 1}));
  EXPECT_EQ(NiceChartAxis(4), (ChartAxis{.max = 4, .step = 1}));
}

TEST(UsageReportTest, ChartAxisUsesRoundStepsAndAtMostFiveGridlines)
{
  EXPECT_EQ(NiceChartAxis(5), (ChartAxis{.max = 5, .step = 1}));
  EXPECT_EQ(NiceChartAxis(6), (ChartAxis{.max = 6, .step = 2}));
  EXPECT_EQ(NiceChartAxis(9), (ChartAxis{.max = 10, .step = 2}));
  EXPECT_EQ(NiceChartAxis(11), (ChartAxis{.max = 15, .step = 5}));
  EXPECT_EQ(NiceChartAxis(48), (ChartAxis{.max = 50, .step = 10}));
  EXPECT_EQ(NiceChartAxis(51), (ChartAxis{.max = 60, .step = 20}));
  EXPECT_EQ(NiceChartAxis(260), (ChartAxis{.max = 300, .step = 100}));
}

TEST(UsageReportTest, TimeAxisUsesQuarterHoursUpToAnHour)
{
  EXPECT_EQ(NiceTimeAxis(0), (ChartAxis{.max = 60, .step = 15}));
  EXPECT_EQ(NiceTimeAxis(std::int64_t{59} * 60), (ChartAxis{.max = 60, .step = 15}));
  EXPECT_EQ(NiceTimeAxis(std::int64_t{60} * 60), (ChartAxis{.max = 60, .step = 15}));
}

TEST(UsageReportTest, TimeAxisAboveAnHourUsesRoundHours)
{
  EXPECT_EQ(NiceTimeAxis(std::int64_t{61} * 60), (ChartAxis{.max = 240, .step = 60}));
  EXPECT_EQ(NiceTimeAxis(std::int64_t{570} * 60), (ChartAxis{.max = 600, .step = 120}));
  EXPECT_EQ(NiceTimeAxis(std::int64_t{180} * 3600), (ChartAxis{.max = 12000, .step = 3000}));
}

TEST(UsageReportTest, DateNames)
{
  EXPECT_EQ(WeekdayName(kToday), "Tue");
  EXPECT_EQ(WeekdayName(DaysAgo(2)), "Sun");
  EXPECT_EQ(ShortDate(kToday), "15 Dec");
  EXPECT_EQ(ShortDate(Date(2026, 11, 3)), "3 Nov");
  EXPECT_EQ(LongDate(kToday), "15 Dec 2026");
}

// --- Periods ---

TEST(UsageReportTest, WeekStartsOnMonday)
{
  EXPECT_EQ(PeriodStart(UsagePeriod::kWeek, kToday), Date(2026, 12, 14));
  EXPECT_EQ(PeriodEnd(UsagePeriod::kWeek, kToday), Date(2026, 12, 20));
  EXPECT_EQ(PeriodStart(UsagePeriod::kWeek, Date(2026, 12, 14)), Date(2026, 12, 14));
  EXPECT_EQ(PeriodStart(UsagePeriod::kWeek, Date(2026, 12, 20)), Date(2026, 12, 14));
  EXPECT_EQ(PeriodStart(UsagePeriod::kWeek, Date(2026, 1, 1)), Date(2025, 12, 29));
}

TEST(UsageReportTest, MonthAndYearAreCalendarOnes)
{
  EXPECT_EQ(PeriodStart(UsagePeriod::kMonth, kToday), Date(2026, 12, 1));
  EXPECT_EQ(PeriodEnd(UsagePeriod::kMonth, kToday), Date(2026, 12, 31));
  EXPECT_EQ(PeriodEnd(UsagePeriod::kMonth, Date(2028, 2, 10)), Date(2028, 2, 29));
  EXPECT_EQ(PeriodStart(UsagePeriod::kYear, kToday), Date(2026, 1, 1));
  EXPECT_EQ(PeriodEnd(UsagePeriod::kYear, kToday), Date(2026, 12, 31));
}

TEST(UsageReportTest, ShiftPeriodGoesToTheStartOfAnotherPeriod)
{
  EXPECT_EQ(ShiftPeriod(UsagePeriod::kWeek, kToday, -1), Date(2026, 12, 7));
  EXPECT_EQ(ShiftPeriod(UsagePeriod::kWeek, kToday, 3), Date(2027, 1, 4));
  EXPECT_EQ(ShiftPeriod(UsagePeriod::kMonth, Date(2026, 1, 31), 1), Date(2026, 2, 1));
  EXPECT_EQ(ShiftPeriod(UsagePeriod::kMonth, kToday, 1), Date(2027, 1, 1));
  EXPECT_EQ(ShiftPeriod(UsagePeriod::kMonth, kToday, -12), Date(2025, 12, 1));
  EXPECT_EQ(ShiftPeriod(UsagePeriod::kYear, Date(2028, 2, 29), -1), Date(2027, 1, 1));
}

TEST(UsageReportTest, PeriodTitles)
{
  EXPECT_EQ(PeriodTitle(UsagePeriod::kWeek, kToday), "14" + kDash + "20 Dec 2026");
  EXPECT_EQ(PeriodTitle(UsagePeriod::kWeek, Date(2026, 12, 1)), "30 Nov " + kDash + " 6 Dec 2026");
  EXPECT_EQ(PeriodTitle(UsagePeriod::kWeek, Date(2026, 1, 1)),
            "29 Dec 2025 " + kDash + " 4 Jan 2026");
  EXPECT_EQ(PeriodTitle(UsagePeriod::kMonth, kToday), "December 2026");
  EXPECT_EQ(PeriodTitle(UsagePeriod::kYear, kToday), "2026");
}

// --- Columns ---

TEST(UsageReportTest, WeekLabelsEveryDayWithItsWeekdayAndDate)
{
  const PeriodReport report = BuildPeriodReport(UsageHistory{}, UsagePeriod::kWeek, kToday, kToday);

  EXPECT_EQ(report.first, Date(2026, 12, 14));
  EXPECT_EQ(report.last, Date(2026, 12, 20));
  ASSERT_EQ(report.columns.size(), 7U);
  EXPECT_EQ(report.columns.front().label, "Mon");
  EXPECT_EQ(report.columns.front().date, "14 Dec");
  EXPECT_EQ(report.columns.back().label, "Sun");
  EXPECT_EQ(report.columns.back().date, "20 Dec");
  EXPECT_EQ(report.current_column, 1);
}

TEST(UsageReportTest, DaysAfterTodayHaveNoDataYet)
{
  const PeriodReport report = BuildPeriodReport(UsageHistory{}, UsagePeriod::kWeek, kToday, kToday);

  EXPECT_FALSE(report.columns[1].future);
  EXPECT_TRUE(report.columns[2].future);
  EXPECT_EQ(report.columns[2].breaks_detail, "Wed 16 Dec: no data yet");
  EXPECT_EQ(report.columns[2].time_detail, "Wed 16 Dec: no data yet");
}

TEST(UsageReportTest, PastWeekHasNoCurrentColumn)
{
  const PeriodReport report =
      BuildPeriodReport(UsageHistory{}, UsagePeriod::kWeek, DaysAgo(7), kToday);

  EXPECT_EQ(report.title, "7" + kDash + "13 Dec 2026");
  EXPECT_FALSE(report.current_column.has_value());
  EXPECT_FALSE(report.columns.back().future);
}

TEST(UsageReportTest, MonthLabelsItsMondays)
{
  const PeriodReport report =
      BuildPeriodReport(UsageHistory{}, UsagePeriod::kMonth, kToday, kToday);

  ASSERT_EQ(report.columns.size(), 31U);
  EXPECT_EQ(report.columns[0].label, "");
  EXPECT_EQ(report.columns[6].label, "7 Dec");
  EXPECT_EQ(report.columns[6].date, "") << "the label is the date already";
  EXPECT_EQ(report.columns[13].label, "14 Dec");
  EXPECT_EQ(report.columns[27].label, "28 Dec");
  EXPECT_EQ(report.columns[14].label, "");
  EXPECT_EQ(report.current_column, 14);
}

TEST(UsageReportTest, MonthHasAColumnPerDay)
{
  EXPECT_EQ(BuildPeriodReport(UsageHistory{}, UsagePeriod::kMonth, Date(2026, 2, 1), kToday)
                .columns.size(),
            28U);
  EXPECT_EQ(BuildPeriodReport(UsageHistory{}, UsagePeriod::kMonth, Date(2028, 2, 1), kToday)
                .columns.size(),
            29U);
}

TEST(UsageReportTest, YearHasAColumnPerMonth)
{
  UsageHistory history;
  AddBreaks(history, Date(2026, 11, 2), 2, 1);
  AddBreaks(history, Date(2026, 11, 30), 1);
  history.AddTrackedTime(Date(2026, 11, 2), 4h);
  history.AddTrackedTime(Date(2026, 11, 30), 6h);
  AddBreaks(history, kToday, 5);

  const PeriodReport report = BuildPeriodReport(history, UsagePeriod::kYear, kToday, kToday);

  ASSERT_EQ(report.columns.size(), 12U);
  EXPECT_EQ(report.columns[0].label, "Jan");
  EXPECT_EQ(report.columns[11].label, "Dec");
  EXPECT_EQ(report.columns[10].taken, 3);
  EXPECT_EQ(report.columns[10].skipped, 1);
  EXPECT_EQ(report.columns[10].tracked_seconds, 10 * 3600);
  EXPECT_EQ(report.columns[11].taken, 5);
  EXPECT_EQ(report.current_column, 11);
  EXPECT_EQ(report.columns[10].breaks_detail, "November 2026: 3 breaks taken, 1 skipped");
  EXPECT_EQ(report.columns[10].time_detail, "November 2026: 10 h tracked, 5 h per active day");
  EXPECT_EQ(report.columns[0].breaks_detail, "January 2026: no breaks");
  EXPECT_EQ(report.columns[0].time_detail, "January 2026: nothing tracked");
}

TEST(UsageReportTest, MonthsAfterTodayHaveNoDataYet)
{
  const PeriodReport report =
      BuildPeriodReport(UsageHistory{}, UsagePeriod::kYear, Date(2027, 3, 1), kToday);

  EXPECT_TRUE(report.columns[0].future);
  EXPECT_EQ(report.columns[0].breaks_detail, "January 2027: no data yet");
  EXPECT_FALSE(report.current_column.has_value());
}

TEST(UsageReportTest, ColumnsAndTotalsCoverOnlyThePeriod)
{
  UsageHistory history;
  AddBreaks(history, kToday, 1, 1);
  AddBreaks(history, Date(2026, 12, 14), 1);
  history.AddTrackedTime(Date(2026, 12, 14), 2h);
  AddBreaks(history, Date(2026, 12, 13), 1);
  history.AddTrackedTime(Date(2026, 12, 13), 5h);
  AddBreaks(history, Date(2026, 11, 20), 4);

  const PeriodReport week = BuildPeriodReport(history, UsagePeriod::kWeek, kToday, kToday);
  EXPECT_EQ(week.columns[1].taken, 1);
  EXPECT_EQ(week.columns[1].skipped, 1);
  EXPECT_EQ(week.columns[0].tracked_seconds, 2 * 3600);
  EXPECT_EQ(week.breaks_taken, 2);
  EXPECT_EQ(week.breaks_skipped, 1);
  EXPECT_EQ(week.tracked_time, "2 h");

  const PeriodReport month = BuildPeriodReport(history, UsagePeriod::kMonth, kToday, kToday);
  EXPECT_EQ(month.breaks_taken, 3);
  EXPECT_EQ(month.tracked_time, "7 h");

  const PeriodReport year = BuildPeriodReport(history, UsagePeriod::kYear, kToday, kToday);
  EXPECT_EQ(year.breaks_taken, 7);
}

TEST(UsageReportTest, DailyAverageCountsOnlyDaysWithTimeTracked)
{
  UsageHistory history;
  history.AddTrackedTime(Date(2026, 12, 7), 2h);
  history.AddTrackedTime(Date(2026, 12, 8), 4h);
  history.AddTrackedTime(Date(2026, 12, 9), 30s);

  const PeriodReport report =
      BuildPeriodReport(history, UsagePeriod::kWeek, Date(2026, 12, 9), kToday);

  EXPECT_EQ(report.active_days, 2);
  EXPECT_EQ(report.average_seconds, (3 * 3600) + 15);
  EXPECT_EQ(report.daily_average, "3 h");
}

TEST(UsageReportTest, DailyAverageWithoutTimeTrackedIsADash)
{
  UsageHistory history;
  AddBreaks(history, kToday, 2);

  const PeriodReport report = BuildPeriodReport(history, UsagePeriod::kWeek, kToday, kToday);

  EXPECT_EQ(report.active_days, 0);
  EXPECT_FALSE(report.average_seconds.has_value());
  EXPECT_EQ(report.daily_average, kDash);
}

TEST(UsageReportTest, AxesFitTheBusiestColumn)
{
  UsageHistory history;
  AddBreaks(history, DaysAgo(1), 7, 1);
  history.AddTrackedTime(DaysAgo(1), 9h + 30min);

  const PeriodReport report = BuildPeriodReport(history, UsagePeriod::kWeek, kToday, kToday);

  EXPECT_EQ(report.breaks_axis, (ChartAxis{.max = 8, .step = 2}));
  EXPECT_EQ(report.time_axis, (ChartAxis{.max = 600, .step = 120}));
}

TEST(UsageReportTest, DetailsNameTheDayAndGiveItsNumbers)
{
  UsageHistory history;
  AddBreaks(history, kToday, 1);
  AddBreaks(history, DaysAgo(1), 2, 1);
  history.AddTrackedTime(DaysAgo(1), 5h + 32min);

  const PeriodReport week = BuildPeriodReport(history, UsagePeriod::kWeek, kToday, kToday);
  EXPECT_EQ(week.columns[1].breaks_detail, "Today: 1 break taken, 0 skipped");
  EXPECT_EQ(week.columns[1].time_detail, "Today: nothing tracked");
  EXPECT_EQ(week.columns[0].breaks_detail, "Yesterday: 2 breaks taken, 1 skipped");
  EXPECT_EQ(week.columns[0].time_detail, "Yesterday: 5 h 32 min tracked");

  const PeriodReport last_week = BuildPeriodReport(history, UsagePeriod::kWeek, DaysAgo(7), kToday);
  EXPECT_EQ(last_week.columns[4].breaks_detail, "Fri 11 Dec: no breaks");
}

// --- Year calendar ---

TEST(UsageReportTest, YearCalendarRunsFromTheWeekOfTheFirstToTheWeekOfTheLastDay)
{
  const YearCalendar calendar =
      BuildPeriodReport(UsageHistory{}, UsagePeriod::kYear, kToday, kToday).calendar;

  // Monday 29 December 2025 to Sunday 3 January 2027.
  EXPECT_EQ(calendar.weeks, 53);
  ASSERT_EQ(calendar.days.size(), 371U);
  EXPECT_FALSE(calendar.days[2].in_year);
  EXPECT_TRUE(calendar.days[3].in_year);
  EXPECT_TRUE(calendar.days[367].in_year);
  EXPECT_FALSE(calendar.days[368].in_year);
  EXPECT_EQ(calendar.days[2].detail, "");
}

TEST(UsageReportTest, YearCalendarPlacesTheMonthNamesAtTheirFirstDay)
{
  const YearCalendar calendar =
      BuildPeriodReport(UsageHistory{}, UsagePeriod::kYear, kToday, kToday).calendar;

  ASSERT_EQ(calendar.months.size(), 12U);
  EXPECT_EQ(calendar.months[0], (CalendarMonth{.label = "Jan", .week = 0}));
  EXPECT_EQ(calendar.months[1], (CalendarMonth{.label = "Feb", .week = 4}));
  EXPECT_EQ(calendar.months[11], (CalendarMonth{.label = "Dec", .week = 48}));
}

TEST(UsageReportTest, YearCalendarMarksTodayAndTheDaysAfterIt)
{
  UsageHistory history;
  AddBreaks(history, kToday, 2);

  const YearCalendar calendar =
      BuildPeriodReport(history, UsagePeriod::kYear, kToday, kToday).calendar;

  ASSERT_EQ(calendar.today, 351);
  EXPECT_EQ(calendar.days[351].detail, "Today: 2 breaks taken, 0 skipped, 0 min tracked");
  EXPECT_FALSE(calendar.days[351].future);
  EXPECT_TRUE(calendar.days[352].future);
  EXPECT_EQ(calendar.days[352].detail, "Wed 16 Dec: no data yet");
}

TEST(UsageReportTest, YearCalendarShadesTheDaysUpToTheBusiestOne)
{
  UsageHistory history;
  AddBreaks(history, Date(2026, 3, 2), 8);
  AddBreaks(history, Date(2026, 3, 3), 1);
  AddBreaks(history, Date(2026, 3, 4), 3);
  AddBreaks(history, Date(2026, 3, 5), 7, 4);
  // A busier day outside the year does not change the scale.
  AddBreaks(history, Date(2025, 12, 29), 20);

  const YearCalendar calendar =
      BuildPeriodReport(history, UsagePeriod::kYear, kToday, kToday).calendar;
  const auto level = [&](year_month_day date)
  {
    const auto index =
        (std::chrono::sys_days{date} - std::chrono::sys_days{Date(2025, 12, 29)}).count();
    return calendar.days.at(static_cast<std::size_t>(index)).level;
  };

  EXPECT_EQ(level(Date(2026, 3, 2)), 4);
  EXPECT_EQ(level(Date(2026, 3, 3)), 1);
  EXPECT_EQ(level(Date(2026, 3, 4)), 2);
  EXPECT_EQ(level(Date(2026, 3, 5)), 4) << "only the breaks taken count";
  EXPECT_EQ(level(Date(2026, 3, 6)), 0);
  EXPECT_EQ(level(Date(2025, 12, 29)), 0);
}

TEST(UsageReportTest, OnlyAYearHasACalendar)
{
  EXPECT_EQ(BuildPeriodReport(UsageHistory{}, UsagePeriod::kMonth, kToday, kToday).calendar,
            YearCalendar{});
}

// --- All-time summary ---

TEST(UsageReportTest, AllTimeSummaryStartsAtTheFirstDay)
{
  UsageHistory history;
  history.RecordBreak(DaysAgo(40), BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kLong, false);
  history.AddTrackedTime(DaysAgo(40), 12h + 5min);

  EXPECT_EQ(AllTimeSummary(history, kToday),
            "Since 5 Nov 2026: 1 break taken, 1 skipped, 12 h 5 min tracked");
}

TEST(UsageReportTest, AllTimeSummaryForAHistoryThatStartedToday)
{
  UsageHistory history;
  AddBreaks(history, kToday, 2);

  EXPECT_EQ(AllTimeSummary(history, kToday),
            "Since today: 2 breaks taken, 0 skipped, 0 min tracked");
}

TEST(UsageReportTest, AllTimeSummaryForAnEmptyHistory)
{
  EXPECT_EQ(AllTimeSummary(UsageHistory{}, kToday), "No history yet.");
}

}  // namespace
}  // namespace blinkbreak
