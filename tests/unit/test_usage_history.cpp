/// @file test_usage_history.cpp
/// @brief Unit tests for UsageHistory and statistics.json.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "core/usage_history.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;
using std::chrono::December;
using std::chrono::February;
using std::chrono::January;
using std::chrono::year_month_day;

constexpr year_month_day kToday{std::chrono::year{2026}, December, std::chrono::day{15}};
constexpr year_month_day kYesterday{std::chrono::year{2026}, December, std::chrono::day{14}};
constexpr year_month_day kLastWeek{std::chrono::year{2026}, December, std::chrono::day{8}};

TEST(UsageDateTest, DateKeyIsIsoDate)
{
  EXPECT_EQ(DateKey(kToday), "2026-12-15");
  EXPECT_EQ(DateKey(year_month_day{std::chrono::year{2027}, January, std::chrono::day{3}}),
            "2027-01-03");
}

TEST(UsageDateTest, ParseDateKeyReadsIsoDates)
{
  EXPECT_EQ(ParseDateKey("2026-12-15"), kToday);
  EXPECT_EQ(ParseDateKey("2028-02-29"),
            (year_month_day{std::chrono::year{2028}, February, std::chrono::day{29}}));
}

TEST(UsageDateTest, ParseDateKeyRejectsOtherText)
{
  EXPECT_FALSE(ParseDateKey(""));
  EXPECT_FALSE(ParseDateKey("2026-12-5"));
  EXPECT_FALSE(ParseDateKey("2026/12/15"));
  EXPECT_FALSE(ParseDateKey("2026-1a-15"));
  EXPECT_FALSE(ParseDateKey("2026-13-01"));
  EXPECT_FALSE(ParseDateKey("2027-02-29"));
}

TEST(UsageDateTest, LocalTodayIsAValidDate)
{
  EXPECT_TRUE(LocalToday().ok());
}

TEST(UsageHistoryTest, NewHistoryIsEmpty)
{
  const UsageHistory history;

  EXPECT_TRUE(history.Entries().empty());
  EXPECT_FALSE(history.FirstDay());
  EXPECT_EQ(history.Totals(), UsageTotals{});
  EXPECT_EQ(history.Day(kToday), DailyUsage{.date = "2026-12-15"});
}

TEST(UsageHistoryTest, CountsTakenAndSkippedBreaksPerType)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kShort, false);
  history.RecordBreak(kToday, BreakType::kLong, true);
  history.RecordBreak(kToday, BreakType::kLong, false);
  history.RecordBreak(kToday, BreakType::kLong, false);

  const DailyUsage day = history.Day(kToday);
  EXPECT_EQ(day.short_breaks, 2);
  EXPECT_EQ(day.short_skipped, 1);
  EXPECT_EQ(day.long_breaks, 1);
  EXPECT_EQ(day.long_skipped, 2);
  EXPECT_EQ(day.BreaksTaken(), 3);
  EXPECT_EQ(day.BreaksSkipped(), 3);
}

TEST(UsageHistoryTest, IdleBreaksCountAsTaken)
{
  UsageHistory history;
  history.RecordIdleBreak(kToday, BreakType::kShort);
  history.RecordIdleBreak(kToday, BreakType::kLong);

  const DailyUsage day = history.Day(kToday);
  EXPECT_EQ(day.short_breaks, 1);
  EXPECT_EQ(day.long_breaks, 1);
  EXPECT_EQ(day.idle_breaks, 2);
  EXPECT_EQ(day.BreaksSkipped(), 0);
}

TEST(UsageHistoryTest, TrackedTimeKeepsPartsOfASecond)
{
  UsageHistory history;
  for (int i = 0; i < 25; ++i)
  {
    history.AddTrackedTime(kToday, 100ms);
  }

  EXPECT_EQ(history.Day(kToday).tracked_seconds, 2);

  history.AddTrackedTime(kToday, 500ms);
  EXPECT_EQ(history.Day(kToday).tracked_seconds, 3);
}

TEST(UsageHistoryTest, TimeShorterThanASecondAddsNoEntry)
{
  UsageHistory history;
  history.AddTrackedTime(kToday, 400ms);
  history.AddTrackedTime(kToday, -5s);

  EXPECT_TRUE(history.Entries().empty());
}

TEST(UsageHistoryTest, EachDayGetsItsOwnEntryInDateOrder)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);
  // A clock set back still adds to the earlier day, before today's entry.
  history.RecordBreak(kLastWeek, BreakType::kShort, false);
  history.RecordBreak(kYesterday, BreakType::kLong, true);

  ASSERT_EQ(history.Entries().size(), 3U);
  EXPECT_EQ(history.Entries()[0].date, "2026-12-08");
  EXPECT_EQ(history.Entries()[1].date, "2026-12-14");
  EXPECT_EQ(history.Entries()[2].date, "2026-12-15");
  EXPECT_EQ(history.FirstDay(), kLastWeek);
}

TEST(UsageHistoryTest, DaysFillsDaysWithoutActivity)
{
  UsageHistory history;
  history.RecordBreak(kYesterday, BreakType::kShort, true);
  history.RecordBreak(kLastWeek, BreakType::kShort, true);

  const auto days = history.Days(kToday, 7);

  ASSERT_EQ(days.size(), 7U);
  EXPECT_EQ(days.front().date, "2026-12-09");
  EXPECT_EQ(days.back().date, "2026-12-15");
  EXPECT_EQ(days[5].date, "2026-12-14");
  EXPECT_EQ(days[5].short_breaks, 1);
  EXPECT_EQ(days.back().BreaksTaken(), 0);
}

TEST(UsageHistoryTest, DaysCrossesAMonthEnd)
{
  const UsageHistory history;
  const auto days =
      history.Days(year_month_day{std::chrono::year{2027}, January, std::chrono::day{2}}, 4);

  ASSERT_EQ(days.size(), 4U);
  EXPECT_EQ(days[0].date, "2026-12-30");
  EXPECT_EQ(days[3].date, "2027-01-02");
}

TEST(UsageHistoryTest, TotalsAddUpEveryDay)
{
  UsageHistory history;
  history.RecordBreak(kLastWeek, BreakType::kShort, true);
  history.RecordBreak(kYesterday, BreakType::kLong, false);
  history.RecordIdleBreak(kToday, BreakType::kShort);
  history.AddTrackedTime(kYesterday, 90s);
  history.AddTrackedTime(kToday, 30s);

  EXPECT_EQ(history.Totals(),
            (UsageTotals{.breaks_taken = 2, .breaks_skipped = 1, .tracked_seconds = 120}));
}

TEST(UsageHistoryTest, JsonRoundTrips)
{
  UsageHistory history;
  history.RecordBreak(kYesterday, BreakType::kShort, true);
  history.RecordBreak(kToday, BreakType::kLong, false);
  history.RecordIdleBreak(kToday, BreakType::kShort);
  history.AddTrackedTime(kToday, 3723s);

  const auto loaded = UsageHistory::FromJson(history.ToJson());

  ASSERT_TRUE(loaded) << loaded.error();
  EXPECT_EQ(loaded->Entries(), history.Entries());
}

TEST(UsageHistoryTest, JsonHasAVersionAndNamedFields)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);

  const std::string json = history.ToJson();

  EXPECT_NE(json.find("\"version\":1"), std::string::npos) << json;
  EXPECT_NE(json.find("\"date\":\"2026-12-15\""), std::string::npos) << json;
  EXPECT_NE(json.find("\"short_breaks\":1"), std::string::npos) << json;
  EXPECT_NE(json.find("\"tracked_seconds\":0"), std::string::npos) << json;
}

TEST(UsageHistoryTest, FromJsonIgnoresUnknownFields)
{
  const auto loaded = UsageHistory::FromJson(
      R"({"version":2,"future":true,"days":[{"date":"2026-12-15","short_breaks":3,"mood":"good"}]})");

  ASSERT_TRUE(loaded) << loaded.error();
  EXPECT_EQ(loaded->Day(kToday).short_breaks, 3);
}

TEST(UsageHistoryTest, FromJsonCleansUpEntries)
{
  const auto loaded = UsageHistory::FromJson(R"({"version":1,"days":[
      {"date":"2026-12-15","short_breaks":2,"tracked_seconds":60},
      {"date":"not a date","short_breaks":9},
      {"date":"2026-12-08","long_skipped":-4,"long_breaks":1},
      {"date":"2026-12-15","short_breaks":1,"tracked_seconds":30}]})");

  ASSERT_TRUE(loaded) << loaded.error();
  ASSERT_EQ(loaded->Entries().size(), 2U);
  EXPECT_EQ(loaded->Entries()[0].date, "2026-12-08");
  EXPECT_EQ(loaded->Entries()[0].long_skipped, 0);
  EXPECT_EQ(loaded->Entries()[0].long_breaks, 1);
  EXPECT_EQ(loaded->Day(kToday).short_breaks, 3);
  EXPECT_EQ(loaded->Day(kToday).tracked_seconds, 90);
}

TEST(UsageHistoryTest, FromJsonRejectsBrokenText)
{
  EXPECT_FALSE(UsageHistory::FromJson(""));
  EXPECT_FALSE(UsageHistory::FromJson("{\"days\":[{\"date\":"));
  EXPECT_FALSE(UsageHistory::FromJson("{\"days\":\"many\"}"));
}

class UsageHistoryFileTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    dir_ = std::filesystem::temp_directory_path() / "blinkbreak_usage_history_test";
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    path_ = dir_ / "statistics.json";
  }

  void TearDown() override { std::filesystem::remove_all(dir_); }

  std::filesystem::path dir_;
  std::filesystem::path path_;
};

TEST_F(UsageHistoryFileTest, StatisticsFileSitsNextToTheConfig)
{
  EXPECT_EQ(StatisticsPathFor(dir_ / "config.json"), dir_ / "statistics.json");
}

TEST_F(UsageHistoryFileTest, MissingFileIsAnEmptyHistory)
{
  EXPECT_TRUE(LoadUsageHistory(path_).Entries().empty());
  EXPECT_FALSE(std::filesystem::exists(path_));
}

TEST_F(UsageHistoryFileTest, SavedHistoryLoadsAgain)
{
  UsageHistory history;
  history.RecordBreak(kToday, BreakType::kShort, true);
  history.AddTrackedTime(kToday, 61s);

  ASSERT_FALSE(SaveUsageHistory(path_, history.ToJson()));

  EXPECT_EQ(LoadUsageHistory(path_).Entries(), history.Entries());
}

TEST_F(UsageHistoryFileTest, SaveCreatesTheFolder)
{
  const auto nested = dir_ / "BlinkBreak" / "statistics.json";

  ASSERT_FALSE(SaveUsageHistory(nested, UsageHistory{}.ToJson()));

  EXPECT_TRUE(std::filesystem::exists(nested));
}

TEST_F(UsageHistoryFileTest, SaveRefusesEmptyText)
{
  EXPECT_TRUE(SaveUsageHistory(path_, ""));
  EXPECT_FALSE(std::filesystem::exists(path_));
}

TEST_F(UsageHistoryFileTest, BrokenFileIsMovedAsideAndNotOverwritten)
{
  std::ofstream(path_) << "{\"days\":[{\"date\":";

  EXPECT_TRUE(LoadUsageHistory(path_).Entries().empty());

  EXPECT_FALSE(std::filesystem::exists(path_));
  std::ifstream broken(dir_ / "statistics.json.broken");
  const std::string text{std::istreambuf_iterator<char>(broken), std::istreambuf_iterator<char>()};
  EXPECT_EQ(text, "{\"days\":[{\"date\":");
}

}  // namespace
}  // namespace blinkbreak
