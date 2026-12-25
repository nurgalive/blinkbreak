// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file usage_history.hpp
/// @brief The day-by-day record of breaks and screen time, saved as statistics.json.

#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <blinkbreak/types.hpp>

namespace blinkbreak
{

/// @brief What happened on one calendar day.
struct DailyUsage
{
  std::string date;                  ///< The local date, "YYYY-MM-DD".
  int short_breaks = 0;              ///< Short breaks taken, idle ones included.
  int long_breaks = 0;               ///< Long breaks taken, idle ones included.
  int short_skipped = 0;             ///< Short breaks skipped.
  int long_skipped = 0;              ///< Long breaks skipped.
  int idle_breaks = 0;               ///< Breaks counted as taken because the user was away.
  std::int64_t tracked_seconds = 0;  ///< Time the break timers ran.

  /// @brief Breaks of both types taken.
  [[nodiscard]] int BreaksTaken() const { return short_breaks + long_breaks; }

  /// @brief Breaks of both types skipped.
  [[nodiscard]] int BreaksSkipped() const { return short_skipped + long_skipped; }

  bool operator==(const DailyUsage&) const = default;  ///< Compares every member.
};

/// @brief Sums over several days.
struct UsageTotals
{
  int breaks_taken = 0;              ///< Breaks taken, idle ones included.
  int breaks_skipped = 0;            ///< Breaks skipped.
  std::int64_t tracked_seconds = 0;  ///< Time the break timers ran.

  bool operator==(const UsageTotals&) const = default;  ///< Compares every member.
};

/// @brief Formats a date as "YYYY-MM-DD", the form statistics.json stores.
[[nodiscard]] std::string DateKey(std::chrono::year_month_day date);

/// @brief Reads a "YYYY-MM-DD" date. Anything else, or a day that does not exist, gives nullopt.
[[nodiscard]] std::optional<std::chrono::year_month_day> ParseDateKey(std::string_view key);

/// @brief Today's date in the local time zone.
[[nodiscard]] std::chrono::year_month_day LocalToday();

/// @brief The record of breaks and screen time, one entry per day.
///
/// Days without activity have no entry. The entries stay in date order, so a clock set back to an
/// earlier day still adds to that day. Not thread-safe: AppController guards it with its mutex.
class UsageHistory
{
public:
  /// @brief Counts a break that ended: taken when it ran to the end, skipped otherwise.
  void RecordBreak(std::chrono::year_month_day date, BreakType type, bool taken);

  /// @brief Counts a break as taken because the user was away from the computer for its length.
  void RecordIdleBreak(std::chrono::year_month_day date, BreakType type);

  /// @brief Adds time the break timers ran. Parts of a second carry over to the next call.
  void AddTrackedTime(std::chrono::year_month_day date, std::chrono::milliseconds elapsed);

  /// @brief The entry for @p date, or an empty one with that date.
  [[nodiscard]] DailyUsage Day(std::chrono::year_month_day date) const;

  /// @brief The @p count days up to and including @p last, oldest first. Days without activity
  /// are empty entries, so the result always has @p count entries.
  [[nodiscard]] std::vector<DailyUsage> Days(std::chrono::year_month_day last, int count) const;

  /// @brief The sums over every day.
  [[nodiscard]] UsageTotals Totals() const;

  /// @brief The first day with an entry, or nullopt for an empty history.
  [[nodiscard]] std::optional<std::chrono::year_month_day> FirstDay() const;

  /// @brief The entries in date order.
  [[nodiscard]] const std::vector<DailyUsage>& Entries() const { return days_; }

  /// @brief The history as the JSON text of statistics.json.
  [[nodiscard]] std::string ToJson() const;

  /// @brief Reads the JSON text of statistics.json.
  ///
  /// Unknown fields are ignored, so a newer file still loads. Entries with a broken date are
  /// dropped, negative numbers count as zero, and two entries for one day are added together.
  /// @return The history, or a description of the parse error.
  [[nodiscard]] static std::expected<UsageHistory, std::string> FromJson(std::string_view json);

private:
  DailyUsage& EntryFor(std::chrono::year_month_day date);

  std::vector<DailyUsage> days_;
  std::chrono::milliseconds tracked_remainder_{0};
};

/// @brief The statistics file in the folder of @p config_path.
[[nodiscard]] std::filesystem::path StatisticsPathFor(const std::filesystem::path& config_path);

/// @brief Loads the history from @p path.
///
/// A missing file is an empty history. A file that cannot be read as a history is renamed to
/// "<name>.broken", so the next save does not overwrite what it held, and the history starts
/// empty.
[[nodiscard]] UsageHistory LoadUsageHistory(const std::filesystem::path& path);

/// @brief Writes @p json (from UsageHistory::ToJson) to @p path, creating the folder if needed.
/// @return An empty error code on success.
[[nodiscard]] std::error_code SaveUsageHistory(const std::filesystem::path& path,
                                               std::string_view json);

}  // namespace blinkbreak
