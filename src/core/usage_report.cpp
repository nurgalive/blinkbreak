/// @file usage_report.cpp
/// @brief Turns the usage history into what the Statistics tab shows.

#include "usage_report.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <string_view>

namespace blinkbreak
{
namespace
{

constexpr std::array<std::string_view, 7> kWeekdays = {"Sun", "Mon", "Tue", "Wed",
                                                       "Thu", "Fri", "Sat"};
constexpr std::array<std::string_view, 12> kMonths = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/// A week shows every weekday; a longer period shows a date every this many columns.
constexpr int kDaysBetweenDateLabels = 7;

std::chrono::year_month_day DayBefore(std::chrono::year_month_day date, int days_back)
{
  return std::chrono::year_month_day{std::chrono::sys_days{date} - std::chrono::days{days_back}};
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

std::string DayName(std::chrono::year_month_day date, std::chrono::year_month_day today)
{
  if (date == today)
  {
    return "Today";
  }
  if (date == DayBefore(today, 1))
  {
    return "Yesterday";
  }
  return WeekdayName(date) + " " + ShortDate(date);
}

std::string DayDetail(const DailyUsage& usage, std::chrono::year_month_day date,
                      std::chrono::year_month_day today)
{
  const std::string name = DayName(date, today);
  if (usage.BreaksTaken() == 0 && usage.BreaksSkipped() == 0 && usage.tracked_seconds < 60)
  {
    return name + ": nothing tracked";
  }
  return name + ": " + Numbers(usage.BreaksTaken(), usage.BreaksSkipped(), usage.tracked_seconds);
}

}  // namespace

std::string FormatTrackedTime(std::int64_t seconds)
{
  const std::int64_t minutes = std::max<std::int64_t>(seconds, 0) / 60;
  const std::int64_t hours = minutes / 60;
  if (hours == 0)
  {
    return std::format("{} min", minutes);
  }
  if (minutes % 60 == 0)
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

std::string WeekdayName(std::chrono::year_month_day date)
{
  const std::chrono::weekday weekday{std::chrono::sys_days{date}};
  return std::string(kWeekdays.at(weekday.c_encoding()));
}

std::string ShortDate(std::chrono::year_month_day date)
{
  return std::format("{} {}", static_cast<unsigned>(date.day()),
                     kMonths.at(static_cast<unsigned>(date.month()) - 1));
}

std::string LongDate(std::chrono::year_month_day date)
{
  return std::format("{} {}", ShortDate(date), static_cast<int>(date.year()));
}

PeriodReport BuildPeriodReport(const UsageHistory& history, std::chrono::year_month_day today,
                               int days)
{
  PeriodReport report;
  const std::vector<DailyUsage> usage = history.Days(today, days);
  std::int64_t tracked_seconds = 0;
  int largest = 0;
  for (int index = 0; index < static_cast<int>(usage.size()); ++index)
  {
    const DailyUsage& day = usage[static_cast<std::size_t>(index)];
    const int days_back = days - 1 - index;
    const auto date = DayBefore(today, days_back);

    ChartColumn column{.taken = day.BreaksTaken(),
                       .skipped = day.BreaksSkipped(),
                       .detail = DayDetail(day, date, today)};
    if (days <= 7)
    {
      column.label = WeekdayName(date);
    }
    else if (days_back % kDaysBetweenDateLabels == 0)
    {
      column.label = ShortDate(date);
    }
    report.columns.push_back(std::move(column));

    report.breaks_taken += day.BreaksTaken();
    report.breaks_skipped += day.BreaksSkipped();
    tracked_seconds += day.tracked_seconds;
    largest = std::max(largest, day.BreaksTaken() + day.BreaksSkipped());
  }
  report.axis = NiceChartAxis(largest);
  report.tracked_time = FormatTrackedTime(tracked_seconds);
  return report;
}

std::string AllTimeSummary(const UsageHistory& history, std::chrono::year_month_day today)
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
