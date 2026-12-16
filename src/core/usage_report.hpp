/// @file usage_report.hpp
/// @brief Turns the usage history into what the Statistics tab shows.

#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "usage_history.hpp"

namespace blinkbreak
{

/// @brief One day's column in the Statistics tab's chart.
struct ChartColumn
{
  std::string label;   ///< The text under the column; empty for none.
  int taken = 0;       ///< Breaks taken.
  int skipped = 0;     ///< Breaks skipped.
  std::string detail;  ///< The day's numbers in a sentence, for the detail line and screen readers.

  bool operator==(const ChartColumn&) const = default;
};

/// @brief The value scale of the chart: gridlines at 0, step, 2 * step, ... up to max.
struct ChartAxis
{
  int max = 4;
  int step = 1;

  bool operator==(const ChartAxis&) const = default;
};

/// @brief What the Statistics tab shows for the last few days.
struct PeriodReport
{
  std::vector<ChartColumn> columns;  ///< One per day, oldest first, today last.
  ChartAxis axis;
  int breaks_taken = 0;
  int breaks_skipped = 0;
  std::string tracked_time;  ///< The time tracked in these days, from FormatTrackedTime().

  bool operator==(const PeriodReport&) const = default;
};

/// @brief Formats screen time in hours and minutes: "0 min", "45 min", "5 h", "5 h 32 min".
[[nodiscard]] std::string FormatTrackedTime(std::int64_t seconds);

/// @brief A chart scale with round steps (1, 2 or 5 times a power of ten) and at most five
/// gridlines above zero that reaches @p largest. The scale never ends below 4.
[[nodiscard]] ChartAxis NiceChartAxis(int largest);

/// @brief "Mon" to "Sun".
[[nodiscard]] std::string WeekdayName(std::chrono::year_month_day date);

/// @brief "15 Dec".
[[nodiscard]] std::string ShortDate(std::chrono::year_month_day date);

/// @brief "15 Dec 2026".
[[nodiscard]] std::string LongDate(std::chrono::year_month_day date);

/// @brief The chart and the totals for the @p days days up to and including @p today.
///
/// A week labels every column with its weekday. A longer period labels every seventh column,
/// counting back from today, with its date.
[[nodiscard]] PeriodReport BuildPeriodReport(const UsageHistory& history,
                                             std::chrono::year_month_day today, int days);

/// @brief One line about the whole history, such as "Since 3 Dec 2026: 412 breaks taken,
/// 31 skipped, 120 h 5 min tracked".
[[nodiscard]] std::string AllTimeSummary(const UsageHistory& history,
                                         std::chrono::year_month_day today);

}  // namespace blinkbreak
