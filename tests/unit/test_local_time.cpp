// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_local_time.cpp
/// @brief Unit tests for times of day in the local time zone.

#include <chrono>
#include <ctime>

#include <gtest/gtest.h>

#include "core/local_time.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;

/// A moment given by the local calendar and clock.
std::chrono::system_clock::time_point Local(int year, int month, int day, int hour, int minute)
{
  std::tm local{};
  local.tm_year = year - 1900;
  local.tm_mon = month - 1;
  local.tm_mday = day;
  local.tm_hour = hour;
  local.tm_min = minute;
  local.tm_isdst = -1;
  return std::chrono::system_clock::from_time_t(std::mktime(&local));
}

TEST(LocalTimeTest, ParsesTimesOfDay)
{
  EXPECT_EQ(ParseTimeOfDay("06:00"), 6h);
  EXPECT_EQ(ParseTimeOfDay("6:00"), 6h);
  EXPECT_EQ(ParseTimeOfDay("00:00"), 0h);
  EXPECT_EQ(ParseTimeOfDay("23:59"), 23h + 59min);
}

TEST(LocalTimeTest, RejectsAnythingElse)
{
  for (const char* text : {"", "6", "6:0", "24:00", "12:60", "-1:00", "06:00 ", " 6:00", "6.30",
                           "006:00", ":30", "6:", "a:bc", "06:00:00"})
  {
    EXPECT_EQ(ParseTimeOfDay(text), std::nullopt) << "'" << text << "'";
  }
}

TEST(LocalTimeTest, FormatsTwoDigits)
{
  EXPECT_EQ(FormatTimeOfDay(6h), "06:00");
  EXPECT_EQ(FormatTimeOfDay(23h + 5min), "23:05");
  EXPECT_EQ(FormatLocalTime(Local(2026, 12, 15, 9, 7)), "09:07");
}

TEST(LocalTimeTest, InTheAfternoonTheNextMorningIsTomorrow)
{
  EXPECT_EQ(NextLocalTime(Local(2026, 12, 15, 14, 0), 6h), Local(2026, 12, 16, 6, 0));
}

// "Until tomorrow" at one in the morning means after this night, not after the next one.
TEST(LocalTimeTest, AfterMidnightTheNextMorningIsToday)
{
  EXPECT_EQ(NextLocalTime(Local(2026, 12, 16, 1, 0), 6h), Local(2026, 12, 16, 6, 0));
}

TEST(LocalTimeTest, ExactlyAtTheTimeTheNextOneIsTomorrow)
{
  EXPECT_EQ(NextLocalTime(Local(2026, 12, 15, 6, 0), 6h), Local(2026, 12, 16, 6, 0));
}

TEST(LocalTimeTest, CarriesOverIntoTheNextYear)
{
  EXPECT_EQ(NextLocalTime(Local(2026, 12, 31, 20, 0), 6h), Local(2027, 1, 1, 6, 0));
}

// The clocks change in one of these nights in most time zones that have summer time. The result
// is the time the clock shows, so the pause is an hour shorter or longer than on other nights.
TEST(LocalTimeTest, ShowsTheSameClockTimeOnEveryDayOfAYear)
{
  auto now = Local(2026, 1, 1, 14, 0);
  for (int day = 0; day < 366; ++day)
  {
    const auto next = NextLocalTime(now, 6h);
    EXPECT_EQ(FormatLocalTime(next), "06:00") << "day " << day;
    EXPECT_GE(next - now, 15h) << "day " << day;
    EXPECT_LE(next - now, 17h) << "day " << day;
    now = NextLocalTime(next, 14h);
  }
}

}  // namespace
}  // namespace blinkbreak
