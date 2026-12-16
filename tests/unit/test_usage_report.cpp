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
using std::chrono::December;
using std::chrono::November;
using std::chrono::year_month_day;

// A Tuesday.
constexpr year_month_day kToday{std::chrono::year{2026}, December, std::chrono::day{15}};

year_month_day DaysAgo(int days)
{
  return year_month_day{std::chrono::sys_days{kToday} - std::chrono::days{days}};
}

TEST(UsageReportTest, TrackedTimeIsInHoursAndMinutes)
{
  EXPECT_EQ(FormatTrackedTime(0), "0 min");
  EXPECT_EQ(FormatTrackedTime(59), "0 min");
  EXPECT_EQ(FormatTrackedTime(std::int64_t{45} * 60), "45 min");
  EXPECT_EQ(FormatTrackedTime(std::int64_t{5} * 3600), "5 h");
  EXPECT_EQ(FormatTrackedTime((std::int64_t{5} * 3600) + (32 * 60) + 59), "5 h 32 min");
  EXPECT_EQ(FormatTrackedTime(std::int64_t{130} * 3600), "130 h");
  EXPECT_EQ(FormatTrackedTime(-10), "0 min");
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

TEST(UsageReportTest, DateNames)
{
  EXPECT_EQ(WeekdayName(kToday), "Tue");
  EXPECT_EQ(WeekdayName(DaysAgo(2)), "Sun");
  EXPECT_EQ(ShortDate(kToday), "15 Dec");
  EXPECT_EQ(ShortDate(year_month_day{std::chrono::year{2026}, November, std::chrono::day{3}}),
            "3 Nov");
  EXPECT_EQ(LongDate(kToday), "15 Dec 2026");
}

TEST(UsageReportTest, WeekLabelsEveryDayWithItsWeekday)
{
  const PeriodReport report = BuildPeriodReport(UsageHistory{}, kToday, 7);

  ASSERT_EQ(report.columns.size(), 7U);
  EXPECT_EQ(report.columns.front().label, "Wed");
  EXPECT_EQ(report.columns.back().label, "Tue");
}

TEST(UsageReportTest, MonthLabelsEverySeventhDayBackFromToday)
{
  const PeriodReport report = BuildPeriodReport(UsageHistory{}, kToday, 30);

  ASSERT_EQ(report.columns.size(), 30U);
  EXPECT_EQ(report.columns[29].label, "15 Dec");
  EXPECT_EQ(report.columns[22].label, "8 Dec");
  EXPECT_EQ(report.columns[1].label, "17 Nov");
  EXPECT_EQ(report.columns[28].label, "");
  EXPECT_EQ(report.columns[0].label, "");
}

TEST(UsageReportTest, ColumnsAndTotalsCoverOnlyThePeriod)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kShort, false);
  history.RecordBreak(DaysAgo(3), BreakType::kLong, true);
  history.AddTrackedTime(DaysAgo(3), 2h);
  history.RecordBreak(DaysAgo(10), BreakType::kShort, true);
  history.AddTrackedTime(DaysAgo(10), 5h);

  const PeriodReport week = BuildPeriodReport(history, kToday, 7);

  EXPECT_EQ(week.columns[6].taken, 1);
  EXPECT_EQ(week.columns[6].skipped, 1);
  EXPECT_EQ(week.columns[3].taken, 1);
  EXPECT_EQ(week.breaks_taken, 2);
  EXPECT_EQ(week.breaks_skipped, 1);
  EXPECT_EQ(week.tracked_time, "2 h");

  const PeriodReport month = BuildPeriodReport(history, kToday, 30);
  EXPECT_EQ(month.breaks_taken, 3);
  EXPECT_EQ(month.tracked_time, "7 h");
}

TEST(UsageReportTest, AxisFitsTheBusiestDay)
{
  UsageHistory history;
  for (int i = 0; i < 7; ++i)
  {
    history.RecordBreak(DaysAgo(1), BreakType::kShort, true);
  }
  history.RecordBreak(DaysAgo(1), BreakType::kShort, false);

  EXPECT_EQ(BuildPeriodReport(history, kToday, 7).axis, (ChartAxis{.max = 8, .step = 2}));
}

TEST(UsageReportTest, DetailNamesTheDayAndGivesItsNumbers)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);
  history.RecordBreak(DaysAgo(1), BreakType::kShort, true);
  history.RecordBreak(DaysAgo(1), BreakType::kLong, true);
  history.RecordBreak(DaysAgo(1), BreakType::kShort, false);
  history.AddTrackedTime(DaysAgo(1), 5h + 32min);
  history.AddTrackedTime(DaysAgo(4), 10min);

  const PeriodReport report = BuildPeriodReport(history, kToday, 7);

  EXPECT_EQ(report.columns[6].detail, "Today: 1 break taken, 0 skipped, 0 min tracked");
  EXPECT_EQ(report.columns[5].detail, "Yesterday: 2 breaks taken, 1 skipped, 5 h 32 min tracked");
  EXPECT_EQ(report.columns[2].detail, "Fri 11 Dec: 0 breaks taken, 0 skipped, 10 min tracked");
  EXPECT_EQ(report.columns[0].detail, "Wed 9 Dec: nothing tracked");
}

TEST(UsageReportTest, AllTimeSummaryStartsAtTheFirstDay)
{
  UsageHistory history;
  history.RecordBreak(DaysAgo(40), BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kLong, false);
  history.AddTrackedTime(DaysAgo(40), 120h + 5min);

  EXPECT_EQ(AllTimeSummary(history, kToday),
            "Since 5 Nov 2026: 1 break taken, 1 skipped, 120 h 5 min tracked");
}

TEST(UsageReportTest, AllTimeSummaryForAHistoryThatStartedToday)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kShort, true);

  EXPECT_EQ(AllTimeSummary(history, kToday),
            "Since today: 2 breaks taken, 0 skipped, 0 min tracked");
}

TEST(UsageReportTest, AllTimeSummaryForAnEmptyHistory)
{
  EXPECT_EQ(AllTimeSummary(UsageHistory{}, kToday), "No history yet.");
}

}  // namespace
}  // namespace blinkbreak
