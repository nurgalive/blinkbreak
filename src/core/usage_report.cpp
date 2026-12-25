// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file usage_report.cpp
/// @brief Turns the usage history into what the Statistics tab shows.

#include "usage_report.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

namespace blinkbreak
{
namespace
{

using std::chrono::days;
using std::chrono::sys_days;
using std::chrono::year_month_day;

constexpr std::array<std::string_view, 7> kWeekdays = {"Sun", "Mon", "Tue", "Wed",
                                                       "Thu", "Fri", "Sat"};
constexpr std::array<std::string_view, 12> kMonths = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr std::array<std::string_view, 12> kMonthNames = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December"};

/// UTF-8 for "–", which separates the two ends of a week in its title.
constexpr std::string_view kEnDash = "\xE2\x80\x93";

/// A day counts towards the daily average from this much time tracked on.
constexpr std::int64_t kActiveDaySeconds = 60;

/// The year calendar's darkest level, for the days with the most breaks taken.
constexpr int kCalendarLevels = 4;

year_month_day AddDays(year_month_day date, int count)
{
  return year_month_day{sys_days{date} + days{count}};
}

int DaysBetween(year_month_day first, year_month_day last)
{
  return static_cast<int>((sys_days{last} - sys_days{first}).count());
}

std::string_view MonthAbbreviation(std::chrono::month month)
{
  return kMonths.at(static_cast<unsigned>(month) - 1);
}

std::string MonthTitle(year_month_day date)
{
  return std::format("{} {}", kMonthNames.at(static_cast<unsigned>(date.month()) - 1),
                     static_cast<int>(date.year()));
}

std::string CountOf(int count, std::string_view one, std::string_view many)
{
  return std::format("{} {}", count, count == 1 ? one : many);
}

/// "12 breaks taken, 2 skipped, 5 h 32 min tracked".
std::string Numbers(int taken, int skipped, std::int64_t tracked_seconds)
{
  return std::format("{} taken, {} skipped, {} tracked", CountOf(taken, "break", "breaks"), skipped,
                     FormatTrackedTime(tracked_seconds));
}

std::string DayName(year_month_day date, year_month_day today)
{
  if (date == today)
  {
    return "Today";
  }
  if (date == AddDays(today, -1))
  {
    return "Yesterday";
  }
  return WeekdayName(date) + " " + ShortDate(date);
}

/// "<name>: 12 breaks taken, 2 skipped", or "<name>: no breaks".
std::string BreaksDetail(const std::string& name, int taken, int skipped)
{
  if (taken == 0 && skipped == 0)
  {
    return name + ": no breaks";
  }
  return std::format("{}: {} taken, {} skipped", name, CountOf(taken, "break", "breaks"), skipped);
}

/// "<name>: 5 h 32 min tracked", or "<name>: nothing tracked".
std::string TimeDetail(const std::string& name, std::int64_t tracked_seconds)
{
  if (tracked_seconds < kActiveDaySeconds)
  {
    return name + ": nothing tracked";
  }
  return std::format("{}: {} tracked", name, FormatTrackedTime(tracked_seconds));
}

/// All of a day's numbers in one sentence, for the year calendar.
std::string DayDetail(const DailyUsage& usage, const std::string& name)
{
  if (usage.BreaksTaken() == 0 && usage.BreaksSkipped() == 0 &&
      usage.tracked_seconds < kActiveDaySeconds)
  {
    return name + ": nothing tracked";
  }
  return name + ": " + Numbers(usage.BreaksTaken(), usage.BreaksSkipped(), usage.tracked_seconds);
}

std::string FutureDetail(const std::string& name)
{
  return name + ": no data yet";
}

/// The columns of a week or a month: one per day.
void AddDayColumns(PeriodReport& report, const std::vector<DailyUsage>& usage, year_month_day today)
{
  for (int index = 0; std::cmp_less(index, usage.size()); ++index)
  {
    const DailyUsage& day = usage[static_cast<std::size_t>(index)];
    const auto date = AddDays(report.first, index);
    const std::string name = DayName(date, today);

    ChartColumn column{.taken = day.BreaksTaken(),
                       .skipped = day.BreaksSkipped(),
                       .tracked_seconds = day.tracked_seconds,
                       .future = date > today};
    if (report.period == UsagePeriod::kWeek)
    {
      column.label = WeekdayName(date);
      column.date = ShortDate(date);
    }
    else if (std::chrono::weekday{sys_days{date}} == std::chrono::Monday)
    {
      column.label = ShortDate(date);
    }
    column.breaks_detail =
        column.future ? FutureDetail(name) : BreaksDetail(name, column.taken, column.skipped);
    column.time_detail =
        column.future ? FutureDetail(name) : TimeDetail(name, column.tracked_seconds);
    if (date == today)
    {
      report.current_column = index;
    }
    report.columns.push_back(std::move(column));
  }
}

/// The columns of a year: one per month.
void AddMonthColumns(PeriodReport& report, const std::vector<DailyUsage>& usage,
                     year_month_day today)
{
  struct MonthSums
  {
    int taken = 0;
    int skipped = 0;
    std::int64_t tracked_seconds = 0;
    int active_days = 0;
  };
  std::array<MonthSums, 12> sums{};
  for (int index = 0; std::cmp_less(index, usage.size()); ++index)
  {
    const DailyUsage& day = usage[static_cast<std::size_t>(index)];
    MonthSums& month = sums.at(static_cast<unsigned>(AddDays(report.first, index).month()) - 1);
    month.taken += day.BreaksTaken();
    month.skipped += day.BreaksSkipped();
    month.tracked_seconds += day.tracked_seconds;
    month.active_days += day.tracked_seconds >= kActiveDaySeconds ? 1 : 0;
  }

  for (unsigned index = 0; index < sums.size(); ++index)
  {
    const MonthSums& month = sums.at(index);
    const year_month_day first_day{report.first.year(), std::chrono::month{index + 1},
                                   std::chrono::day{1}};
    const std::string name = MonthTitle(first_day);

    ChartColumn column{.label = std::string(MonthAbbreviation(first_day.month())),
                       .taken = month.taken,
                       .skipped = month.skipped,
                       .tracked_seconds = month.tracked_seconds,
                       .future = first_day > today};
    if (column.future)
    {
      column.breaks_detail = FutureDetail(name);
      column.time_detail = FutureDetail(name);
    }
    else
    {
      column.breaks_detail = BreaksDetail(name, month.taken, month.skipped);
      column.time_detail = TimeDetail(name, month.tracked_seconds);
      if (month.active_days > 0)
      {
        column.time_detail += std::format(
            ", {} per active day", FormatTrackedTime(month.tracked_seconds / month.active_days));
      }
    }
    if (today.year() == first_day.year() && today.month() == first_day.month())
    {
      report.current_column = static_cast<int>(index);
    }
    report.columns.push_back(std::move(column));
  }
}

/// The days of the year in week columns, shaded by the breaks taken.
YearCalendar BuildYearCalendar(const UsageHistory& history, std::chrono::year year,
                               year_month_day today)
{
  YearCalendar calendar;
  const year_month_day grid_first =
      PeriodStart(UsagePeriod::kWeek, year / std::chrono::January / 1);
  const year_month_day grid_last = PeriodEnd(UsagePeriod::kWeek, year / std::chrono::December / 31);
  const int day_count = DaysBetween(grid_first, grid_last) + 1;
  calendar.weeks = day_count / 7;

  const std::vector<DailyUsage> usage = history.Days(grid_last, day_count);
  int most_taken = 0;
  for (int index = 0; index < day_count; ++index)
  {
    if (AddDays(grid_first, index).year() == year)
    {
      most_taken = std::max(most_taken, usage[static_cast<std::size_t>(index)].BreaksTaken());
    }
  }

  for (int index = 0; index < day_count; ++index)
  {
    const DailyUsage& day = usage[static_cast<std::size_t>(index)];
    const auto date = AddDays(grid_first, index);
    CalendarDay cell{.in_year = date.year() == year, .future = date > today};
    if (cell.in_year)
    {
      const int taken = day.BreaksTaken();
      // Even steps up to the year's busiest day; any break at all is at least level 1.
      cell.level = taken == 0
                       ? 0
                       : std::clamp(((taken * kCalendarLevels) + most_taken - 1) / most_taken, 1,
                                    kCalendarLevels);
      const std::string name = DayName(date, today);
      cell.detail = cell.future ? FutureDetail(name) : DayDetail(day, name);
    }
    if (date == today)
    {
      calendar.today = index;
    }
    calendar.days.push_back(std::move(cell));
  }

  for (unsigned month = 1; month <= 12; ++month)
  {
    const year_month_day first_day{year, std::chrono::month{month}, std::chrono::day{1}};
    calendar.months.push_back({.label = std::string(MonthAbbreviation(first_day.month())),
                               .week = DaysBetween(grid_first, first_day) / 7});
  }
  return calendar;
}

}  // namespace

std::string FormatTrackedTime(std::int64_t seconds)
{
  constexpr std::int64_t kHoursWithoutMinutes = 100;
  const std::int64_t minutes = std::max<std::int64_t>(seconds, 0) / 60;
  const std::int64_t hours = minutes / 60;
  if (hours == 0)
  {
    return std::format("{} min", minutes);
  }
  if (minutes % 60 == 0 || hours >= kHoursWithoutMinutes)
  {
    return std::format("{} h", hours);
  }
  return std::format("{} h {} min", hours, minutes % 60);
}

ChartAxis NiceChartAxis(int largest)
{
  constexpr int kMaxGridlines = 5;
  if (largest <= 4)
  {
    return {.max = 4, .step = 1};
  }
  for (int scale = 1;; scale *= 10)
  {
    for (const int factor : {1, 2, 5})
    {
      const int step = factor * scale;
      const int lines = (largest + step - 1) / step;
      if (lines <= kMaxGridlines)
      {
        return {.max = lines * step, .step = step};
      }
    }
  }
}

ChartAxis NiceTimeAxis(std::int64_t largest_seconds)
{
  constexpr int kMinutesPerHour = 60;
  constexpr int kQuarterHour = 15;
  const std::int64_t minutes = (std::max<std::int64_t>(largest_seconds, 0) + 59) / 60;
  if (minutes <= kMinutesPerHour)
  {
    return {.max = kMinutesPerHour, .step = kQuarterHour};
  }
  const auto hours = static_cast<int>((minutes + kMinutesPerHour - 1) / kMinutesPerHour);
  const ChartAxis axis = NiceChartAxis(hours);
  return {.max = axis.max * kMinutesPerHour, .step = axis.step * kMinutesPerHour};
}

std::string WeekdayName(year_month_day date)
{
  const std::chrono::weekday weekday{sys_days{date}};
  return std::string(kWeekdays.at(weekday.c_encoding()));
}

std::string ShortDate(year_month_day date)
{
  return std::format("{} {}", static_cast<unsigned>(date.day()), MonthAbbreviation(date.month()));
}

std::string LongDate(year_month_day date)
{
  return std::format("{} {}", ShortDate(date), static_cast<int>(date.year()));
}

year_month_day PeriodStart(UsagePeriod period, year_month_day date)
{
  switch (period)
  {
    case UsagePeriod::kWeek:
    {
      // iso_encoding() counts Monday as 1 and Sunday as 7.
      const std::chrono::weekday weekday{sys_days{date}};
      return AddDays(date, 1 - static_cast<int>(weekday.iso_encoding()));
    }
    case UsagePeriod::kMonth:
      return date.year() / date.month() / 1;
    case UsagePeriod::kYear:
      return date.year() / std::chrono::January / 1;
  }
  return date;
}

year_month_day PeriodEnd(UsagePeriod period, year_month_day date)
{
  switch (period)
  {
    case UsagePeriod::kWeek:
      return AddDays(PeriodStart(period, date), 6);
    case UsagePeriod::kMonth:
      return year_month_day{date.year() / date.month() / std::chrono::last};
    case UsagePeriod::kYear:
      return date.year() / std::chrono::December / 31;
  }
  return date;
}

year_month_day ShiftPeriod(UsagePeriod period, year_month_day date, int count)
{
  switch (period)
  {
    case UsagePeriod::kWeek:
      return AddDays(PeriodStart(period, date), 7 * count);
    case UsagePeriod::kMonth:
      return ((date.year() / date.month()) + std::chrono::months{count}) / 1;
    case UsagePeriod::kYear:
      return (date.year() + std::chrono::years{count}) / std::chrono::January / 1;
  }
  return date;
}

std::string PeriodTitle(UsagePeriod period, year_month_day date)
{
  switch (period)
  {
    case UsagePeriod::kWeek:
    {
      const auto first = PeriodStart(period, date);
      const auto last = PeriodEnd(period, date);
      if (first.year() != last.year())
      {
        return std::format("{} {} {}", LongDate(first), kEnDash, LongDate(last));
      }
      if (first.month() != last.month())
      {
        return std::format("{} {} {}", ShortDate(first), kEnDash, LongDate(last));
      }
      return std::format("{}{}{}", static_cast<unsigned>(first.day()), kEnDash, LongDate(last));
    }
    case UsagePeriod::kMonth:
      return MonthTitle(date);
    case UsagePeriod::kYear:
      return std::format("{}", static_cast<int>(date.year()));
  }
  return {};
}

PeriodReport BuildPeriodReport(const UsageHistory& history, UsagePeriod period, year_month_day date,
                               year_month_day today)
{
  PeriodReport report{.period = period,
                      .first = PeriodStart(period, date),
                      .last = PeriodEnd(period, date),
                      .title = PeriodTitle(period, date)};
  const std::vector<DailyUsage> usage =
      history.Days(report.last, DaysBetween(report.first, report.last) + 1);
  for (const DailyUsage& day : usage)
  {
    report.breaks_taken += day.BreaksTaken();
    report.breaks_skipped += day.BreaksSkipped();
    report.tracked_seconds += day.tracked_seconds;
    report.active_days += day.tracked_seconds >= kActiveDaySeconds ? 1 : 0;
  }

  if (period == UsagePeriod::kYear)
  {
    AddMonthColumns(report, usage, today);
    report.calendar = BuildYearCalendar(history, report.first.year(), today);
  }
  else
  {
    AddDayColumns(report, usage, today);
  }

  int most_breaks = 0;
  std::int64_t most_seconds = 0;
  for (const ChartColumn& column : report.columns)
  {
    most_breaks = std::max(most_breaks, column.taken + column.skipped);
    most_seconds = std::max(most_seconds, column.tracked_seconds);
  }
  report.breaks_axis = NiceChartAxis(most_breaks);
  report.time_axis = NiceTimeAxis(most_seconds);
  report.tracked_time = FormatTrackedTime(report.tracked_seconds);
  if (report.active_days > 0)
  {
    report.average_seconds = report.tracked_seconds / report.active_days;
    report.daily_average = FormatTrackedTime(*report.average_seconds);
  }
  else
  {
    report.daily_average = std::string(kEnDash);
  }
  return report;
}

std::string AllTimeSummary(const UsageHistory& history, year_month_day today)
{
  const auto first_day = history.FirstDay();
  if (!first_day)
  {
    return "No history yet.";
  }
  const UsageTotals totals = history.Totals();
  const std::string since = *first_day >= today ? "today" : LongDate(*first_day);
  return std::format("Since {}: {}", since,
                     Numbers(totals.breaks_taken, totals.breaks_skipped, totals.tracked_seconds));
}

}  // namespace blinkbreak
