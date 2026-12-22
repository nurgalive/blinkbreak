// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file local_time.cpp
/// @brief Times of day in the local time zone, for pauses that end at a clock time.

#include "local_time.hpp"

#include <ctime>
#include <format>

namespace blinkbreak
{
namespace
{

std::tm ToLocal(std::chrono::system_clock::time_point time)
{
  const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &seconds);
#else
  localtime_r(&seconds, &local);
#endif
  return local;
}

/// Reads one or two digits.
std::optional<int> ParseTwoDigits(std::string_view text)
{
  if (text.empty() || text.size() > 2 ||
      text.find_first_not_of("0123456789") != std::string_view::npos)
  {
    return std::nullopt;
  }
  int value = 0;
  for (const char digit : text)
  {
    value = (value * 10) + (digit - '0');
  }
  return value;
}

}  // namespace

std::optional<std::chrono::minutes> ParseTimeOfDay(std::string_view text)
{
  const auto colon = text.find(':');
  if (colon == std::string_view::npos || text.size() - colon != 3)
  {
    return std::nullopt;
  }
  const auto hours = ParseTwoDigits(text.substr(0, colon));
  const auto minutes = ParseTwoDigits(text.substr(colon + 1));
  if (!hours || !minutes || *hours > 23 || *minutes > 59)
  {
    return std::nullopt;
  }
  return std::chrono::hours(*hours) + std::chrono::minutes(*minutes);
}

std::string FormatTimeOfDay(std::chrono::minutes time_of_day)
{
  return std::format("{:02}:{:02}", time_of_day.count() / 60, time_of_day.count() % 60);
}

std::chrono::system_clock::time_point NextLocalTime(std::chrono::system_clock::time_point now,
                                                    std::chrono::minutes time_of_day)
{
  // Two days are enough: today's time is either still to come, or tomorrow's is next.
  for (int days_ahead = 0; days_ahead <= 2; ++days_ahead)
  {
    std::tm local = ToLocal(now);
    local.tm_mday += days_ahead;  // mktime() carries over into the next month.
    local.tm_hour = static_cast<int>(time_of_day.count() / 60);
    local.tm_min = static_cast<int>(time_of_day.count() % 60);
    local.tm_sec = 0;
    local.tm_isdst = -1;  // Summer or winter time as on that day, not as now.
    const std::time_t candidate = std::mktime(&local);
    if (candidate != static_cast<std::time_t>(-1) &&
        std::chrono::system_clock::from_time_t(candidate) > now)
    {
      return std::chrono::system_clock::from_time_t(candidate);
    }
  }
  return now + std::chrono::hours(24);
}

std::string FormatLocalTime(std::chrono::system_clock::time_point time)
{
  const std::tm local = ToLocal(time);
  return std::format("{:02}:{:02}", local.tm_hour, local.tm_min);
}

}  // namespace blinkbreak
