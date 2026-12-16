/// @file usage_history.cpp
/// @brief The day-by-day record of breaks and screen time, saved as statistics.json.

#include "usage_history.hpp"

#include <algorithm>
#include <ctime>
#include <format>
#include <fstream>
#include <iterator>
#include <utility>

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

#include "atomic_file.hpp"
#include "blinkbreak/path_text.hpp"

namespace blinkbreak
{
namespace
{

/// The layout of statistics.json. Version 1 is the first one.
struct UsageHistoryFile
{
  int version = 1;
  std::vector<DailyUsage> days;
};

std::chrono::year_month_day DayBefore(std::chrono::year_month_day date, int days_back)
{
  return std::chrono::year_month_day{std::chrono::sys_days{date} - std::chrono::days{days_back}};
}

}  // namespace
}  // namespace blinkbreak

template <>
struct glz::meta<blinkbreak::DailyUsage>
{
  using T = blinkbreak::DailyUsage;
  static constexpr auto value = glz::object(
      "date", &T::date, "short_breaks", &T::short_breaks, "long_breaks", &T::long_breaks,
      "short_skipped", &T::short_skipped, "long_skipped", &T::long_skipped, "idle_breaks",
      &T::idle_breaks, "tracked_seconds", &T::tracked_seconds);
};

template <>
struct glz::meta<blinkbreak::UsageHistoryFile>
{
  using T = blinkbreak::UsageHistoryFile;
  static constexpr auto value = glz::object("version", &T::version, "days", &T::days);
};

namespace blinkbreak
{

std::string DateKey(std::chrono::year_month_day date)
{
  return std::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()),
                     static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()));
}

std::optional<std::chrono::year_month_day> ParseDateKey(std::string_view key)
{
  if (key.size() != 10 || key[4] != '-' || key[7] != '-')
  {
    return std::nullopt;
  }
  auto number = [key](std::size_t from, std::size_t length) -> std::optional<int>
  {
    int value = 0;
    for (std::size_t i = from; i < from + length; ++i)
    {
      if (key[i] < '0' || key[i] > '9')
      {
        return std::nullopt;
      }
      value = (value * 10) + (key[i] - '0');
    }
    return value;
  };
  const auto year = number(0, 4);
  const auto month = number(5, 2);
  const auto day = number(8, 2);
  if (!year || !month || !day)
  {
    return std::nullopt;
  }
  const std::chrono::year_month_day date{std::chrono::year{*year},
                                         std::chrono::month{static_cast<unsigned>(*month)},
                                         std::chrono::day{static_cast<unsigned>(*day)}};
  if (!date.ok())
  {
    return std::nullopt;
  }
  return date;
}

std::chrono::year_month_day LocalToday()
{
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return std::chrono::year_month_day{std::chrono::year{local.tm_year + 1900},
                                     std::chrono::month{static_cast<unsigned>(local.tm_mon + 1)},
                                     std::chrono::day{static_cast<unsigned>(local.tm_mday)}};
}

DailyUsage& UsageHistory::EntryFor(std::chrono::year_month_day date)
{
  std::string key = DateKey(date);
  // Usually today, the last entry.
  if (!days_.empty() && days_.back().date == key)
  {
    return days_.back();
  }
  auto it = std::lower_bound(days_.begin(), days_.end(), key,
                             [](const DailyUsage& entry, const std::string& value)
                             { return entry.date < value; });
  if (it != days_.end() && it->date == key)
  {
    return *it;
  }
  return *days_.insert(it, DailyUsage{.date = std::move(key)});
}

void UsageHistory::RecordBreak(std::chrono::year_month_day date, BreakType type, bool taken)
{
  DailyUsage& entry = EntryFor(date);
  if (type == BreakType::kShort)
  {
    ++(taken ? entry.short_breaks : entry.short_skipped);
  }
  else
  {
    ++(taken ? entry.long_breaks : entry.long_skipped);
  }
}

void UsageHistory::RecordIdleBreak(std::chrono::year_month_day date, BreakType type)
{
  DailyUsage& entry = EntryFor(date);
  ++(type == BreakType::kShort ? entry.short_breaks : entry.long_breaks);
  ++entry.idle_breaks;
}

void UsageHistory::AddTrackedTime(std::chrono::year_month_day date,
                                  std::chrono::milliseconds elapsed)
{
  if (elapsed <= std::chrono::milliseconds::zero())
  {
    return;
  }
  tracked_remainder_ += elapsed;
  const auto whole_seconds = std::chrono::duration_cast<std::chrono::seconds>(tracked_remainder_);
  if (whole_seconds.count() == 0)
  {
    return;
  }
  tracked_remainder_ -= whole_seconds;
  EntryFor(date).tracked_seconds += whole_seconds.count();
}

DailyUsage UsageHistory::Day(std::chrono::year_month_day date) const
{
  std::string key = DateKey(date);
  auto it = std::lower_bound(days_.begin(), days_.end(), key,
                             [](const DailyUsage& entry, const std::string& value)
                             { return entry.date < value; });
  if (it != days_.end() && it->date == key)
  {
    return *it;
  }
  return DailyUsage{.date = std::move(key)};
}

std::vector<DailyUsage> UsageHistory::Days(std::chrono::year_month_day last, int count) const
{
  std::vector<DailyUsage> result;
  result.reserve(static_cast<std::size_t>(std::max(count, 0)));
  for (int back = count - 1; back >= 0; --back)
  {
    result.push_back(Day(DayBefore(last, back)));
  }
  return result;
}

UsageTotals UsageHistory::Totals() const
{
  UsageTotals totals;
  for (const DailyUsage& entry : days_)
  {
    totals.breaks_taken += entry.BreaksTaken();
    totals.breaks_skipped += entry.BreaksSkipped();
    totals.tracked_seconds += entry.tracked_seconds;
  }
  return totals;
}

std::optional<std::chrono::year_month_day> UsageHistory::FirstDay() const
{
  if (days_.empty())
  {
    return std::nullopt;
  }
  return ParseDateKey(days_.front().date);
}

std::string UsageHistory::ToJson() const
{
  const UsageHistoryFile file{.days = days_};
  std::string json;
  if (glz::write_json(file, json))
  {
    return {};
  }
  return json;
}

std::expected<UsageHistory, std::string> UsageHistory::FromJson(std::string_view json)
{
  UsageHistoryFile file;
  const std::string buffer(json);
  if (const auto error = glz::read<glz::opts{.error_on_unknown_keys = false}>(file, buffer))
  {
    return std::unexpected(glz::format_error(error, buffer));
  }

  UsageHistory history;
  for (DailyUsage& entry : file.days)
  {
    const auto date = ParseDateKey(entry.date);
    if (!date)
    {
      spdlog::warn("Statistics: dropping an entry with the date '{}'", entry.date);
      continue;
    }
    DailyUsage& target = history.EntryFor(*date);
    target.short_breaks += std::max(entry.short_breaks, 0);
    target.long_breaks += std::max(entry.long_breaks, 0);
    target.short_skipped += std::max(entry.short_skipped, 0);
    target.long_skipped += std::max(entry.long_skipped, 0);
    target.idle_breaks += std::max(entry.idle_breaks, 0);
    target.tracked_seconds += std::max<std::int64_t>(entry.tracked_seconds, 0);
  }
  return history;
}

std::filesystem::path StatisticsPathFor(const std::filesystem::path& config_path)
{
  return config_path.parent_path() / "statistics.json";
}

UsageHistory LoadUsageHistory(const std::filesystem::path& path)
{
  std::error_code ec;
  if (!std::filesystem::exists(path, ec))
  {
    spdlog::info("Statistics: no history yet at {}", PathToUtf8(path));
    return {};
  }

  std::string text;
  {
    // std::ifstream takes the path as UTF-16 on Windows.
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
      // Not broken, only unreadable for now (another program may hold it): leave it alone.
      spdlog::warn("Statistics: cannot open {}", PathToUtf8(path));
      return {};
    }
    text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }

  auto history = UsageHistory::FromJson(text);
  if (history)
  {
    spdlog::info("Statistics: loaded {} days from {}", history->Entries().size(), PathToUtf8(path));
    return std::move(*history);
  }
  spdlog::warn("Statistics: cannot read {}: {}", PathToUtf8(path), history.error());

  std::filesystem::path broken = path;
  broken += ".broken";
  std::filesystem::rename(path, broken, ec);
  if (ec)
  {
    spdlog::warn("Statistics: cannot move the unreadable file aside: {}", ec.message());
  }
  else
  {
    spdlog::warn("Statistics: moved the unreadable file to {}", PathToUtf8(broken));
  }
  return {};
}

std::error_code SaveUsageHistory(const std::filesystem::path& path, std::string_view json)
{
  if (json.empty())
  {
    return std::make_error_code(std::errc::invalid_argument);
  }
  std::error_code ec;
  if (const auto parent = path.parent_path(); !parent.empty())
  {
    std::filesystem::create_directories(parent, ec);
    if (ec)
    {
      return ec;
    }
  }
  return WriteFileAtomically(path, json);
}

}  // namespace blinkbreak
