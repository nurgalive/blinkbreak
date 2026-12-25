// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file usage_report.hpp
/// @brief Turns the usage history into what the Statistics tab shows.

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "usage_history.hpp"

namespace blinkbreak
{

/// @brief The span of time the Statistics tab shows.
enum class UsagePeriod
{
  kWeek,   ///< Monday to Sunday, a column per day.
  kMonth,  ///< A calendar month, a column per day.
  kYear,   ///< A calendar year, a column per month and a calendar of the days.
};

/// @brief One column of the Statistics tab's charts: a day, or a month in a year.
struct ChartColumn
{
  std::string label;                 ///< The text under the column; empty for none.
  std::string date;                  ///< A second line under the label: the date, in a week.
  int taken = 0;                     ///< Breaks taken.
  int skipped = 0;                   ///< Breaks skipped.
  std::int64_t tracked_seconds = 0;  ///< Time tracked.
  std::string breaks_detail;  ///< The breaks in a sentence, for the detail line and screen readers.
  std::string time_detail;    ///< The time tracked in a sentence, likewise.
  bool future = false;        ///< The column starts after today, so it has no data yet.

  bool operator==(const ChartColumn&) const = default;  ///< Compares every member.
};

/// @brief The value scale of a chart: gridlines at 0, step, 2 * step, ... up to max.
struct ChartAxis
{
  int max = 4;   ///< The top of the scale.
  int step = 1;  ///< The distance between gridlines.

  bool operator==(const ChartAxis&) const = default;  ///< Compares every member.
};

/// @brief One day of the year calendar.
struct CalendarDay
{
  int level = 0;         ///< 0 for no break taken, 1 to 4 for more and more of them.
  bool in_year = false;  ///< False for the days of the first and last week outside the year.
  bool future = false;   ///< After today.
  std::string detail;    ///< The day's numbers in a sentence; empty outside the year.

  bool operator==(const CalendarDay&) const = default;  ///< Compares every member.
};

/// @brief Where a month's name goes above the year calendar.
struct CalendarMonth
{
  std::string label;  ///< "Jan".
  int week = 0;       ///< The calendar column that holds the month's first day.

  bool operator==(const CalendarMonth&) const = default;  ///< Compares every member.
};

/// @brief The days of a year in columns of weeks, Monday at the top, as on a contribution
/// calendar.
struct YearCalendar
{
  int weeks = 0;                  ///< Columns: from the week of 1 January to that of 31 December.
  std::vector<CalendarDay> days;  ///< weeks * 7 days, week by week, each Monday to Sunday.
  std::vector<CalendarMonth> months;  ///< The twelve month names.
  std::optional<int> today;           ///< Today's index in days, when today is in the year.

  bool operator==(const YearCalendar&) const = default;  ///< Compares every member.
};

/// @brief What the Statistics tab shows for one week, month or year.
struct PeriodReport
{
  UsagePeriod period = UsagePeriod::kWeek;  ///< Week, month or year.
  std::chrono::year_month_day first{};      ///< The period's first day.
  std::chrono::year_month_day last{};       ///< The period's last day.
  std::string title;                        ///< From PeriodTitle().
  std::vector<ChartColumn> columns;         ///< The days, or the months of a year, in order.
  std::optional<int> current_column;        ///< Today's column, or this month's in a year.
  ChartAxis breaks_axis;                    ///< Breaks taken and skipped per column.
  ChartAxis time_axis;                      ///< Minutes tracked per column.
  int breaks_taken = 0;                     ///< Breaks taken in the period.
  int breaks_skipped = 0;                   ///< Breaks skipped in the period.
  std::int64_t tracked_seconds = 0;         ///< Time tracked in the period.
  int active_days = 0;                      ///< Days with at least a minute tracked.
  std::string tracked_time;                 ///< From FormatTrackedTime().
  /// The time tracked per active day, or nullopt without one. A day the computer was not used
  /// does not lower it.
  std::optional<std::int64_t> average_seconds;
  std::string daily_average;  ///< average_seconds from FormatTrackedTime(), or a dash.
  YearCalendar calendar;      ///< Only for a year.

  bool operator==(const PeriodReport&) const = default;  ///< Compares every member.
};

/// @brief Formats screen time in hours and minutes: "0 min", "45 min", "5 h", "5 h 32 min".
/// From 100 hours on, only the hours: "120 h".
[[nodiscard]] std::string FormatTrackedTime(std::int64_t seconds);

/// @brief A chart scale with round steps (1, 2 or 5 times a power of ten) and at most five
/// gridlines above zero that reaches @p largest. The scale never ends below 4.
[[nodiscard]] ChartAxis NiceChartAxis(int largest);

/// @brief A scale in minutes that reaches @p largest_seconds: 15-minute steps up to an hour,
/// then round numbers of hours as in NiceChartAxis().
[[nodiscard]] ChartAxis NiceTimeAxis(std::int64_t largest_seconds);

/// @brief "Mon" to "Sun".
[[nodiscard]] std::string WeekdayName(std::chrono::year_month_day date);

/// @brief "15 Dec".
[[nodiscard]] std::string ShortDate(std::chrono::year_month_day date);

/// @brief "15 Dec 2026".
[[nodiscard]] std::string LongDate(std::chrono::year_month_day date);

/// @brief The first day of the week (a Monday), month or year that holds @p date.
[[nodiscard]] std::chrono::year_month_day PeriodStart(UsagePeriod period,
                                                      std::chrono::year_month_day date);

/// @brief The last day of the week (a Sunday), month or year that holds @p date.
[[nodiscard]] std::chrono::year_month_day PeriodEnd(UsagePeriod period,
                                                    std::chrono::year_month_day date);

/// @brief The first day of the period @p count periods after the one that holds @p date, or
/// before it for a negative @p count.
[[nodiscard]] std::chrono::year_month_day ShiftPeriod(UsagePeriod period,
                                                      std::chrono::year_month_day date, int count);

/// @brief The name of the period that holds @p date: "14–20 Dec 2026", "30 Nov – 6 Dec 2026",
/// "29 Dec 2025 – 4 Jan 2026", "December 2026" or "2026".
[[nodiscard]] std::string PeriodTitle(UsagePeriod period, std::chrono::year_month_day date);

/// @brief The charts, the totals and, for a year, the calendar of the period that holds
/// @p date, as seen on @p today.
///
/// A week labels every column with its weekday, a month labels its Mondays with their date, and
/// a year labels its months.
[[nodiscard]] PeriodReport BuildPeriodReport(const UsageHistory& history, UsagePeriod period,
                                             std::chrono::year_month_day date,
                                             std::chrono::year_month_day today);

/// @brief One line about the whole history, such as "Since 3 Dec 2026: 412 breaks taken,
/// 31 skipped, 120 h tracked".
[[nodiscard]] std::string AllTimeSummary(const UsageHistory& history,
                                         std::chrono::year_month_day today);

}  // namespace blinkbreak
