// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file local_time.hpp
/// @brief Times of day in the local time zone, for pauses that end at a clock time.

#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace blinkbreak
{

/// @brief Reads a time of day such as "06:00", "6:00" or "23:30".
/// @return The minutes since midnight, or nullopt for anything else.
[[nodiscard]] std::optional<std::chrono::minutes> ParseTimeOfDay(std::string_view text);

/// @brief Formats minutes since midnight as "HH:MM".
[[nodiscard]] std::string FormatTimeOfDay(std::chrono::minutes time_of_day);

/// @brief The next moment after @p now at which local clocks show @p time_of_day.
/// @details That can be later on the same day: at 01:00, the next 06:00 is five hours away. On a
/// day when the clocks change, it is still the moment the clock shows that time.
[[nodiscard]] std::chrono::system_clock::time_point NextLocalTime(
    std::chrono::system_clock::time_point now, std::chrono::minutes time_of_day);

/// @brief The local clock time at @p time, as "HH:MM".
[[nodiscard]] std::string FormatLocalTime(std::chrono::system_clock::time_point time);

}  // namespace blinkbreak
