// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_dnd_detector.cpp
/// @brief Unit tests for IDndDetector interface and implementations.

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"
#include "system_tests.hpp"

#ifdef _WIN32
  #include "platform/windows/dnd_detector_win.hpp"
#endif

namespace blinkbreak
{
namespace platform
{
namespace
{

using namespace std::chrono_literals;

// ─────────────────────────────────────────────────────────────────────────────
// Mock DND Detector for testing callback behavior
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Mock DND detector for testing interface behavior.
class MockDndDetector : public IDndDetector
{
public:
  MockDndDetector()
      : running_(false), current_state_(DndState::AcceptsNotifications), polling_interval_(1000ms)
  {
  }

  void Start() override { running_ = true; }

  void Stop() override { running_ = false; }

  [[nodiscard]] bool IsRunning() const override { return running_; }

  [[nodiscard]] DndState GetState() const override { return current_state_; }

  [[nodiscard]] bool IsDndActive() const override
  {
    return current_state_ != DndState::AcceptsNotifications;
  }

  [[nodiscard]] bool IsFullScreenDetected() const override
  {
    return current_state_ == DndState::Busy || current_state_ == DndState::FullScreenD3D ||
           current_state_ == DndState::WindowsStoreApp;
  }

  void SetOnDndChange(std::function<void(bool)> callback) override
  {
    on_dnd_change_ = std::move(callback);
  }

  void SetPollingInterval(std::chrono::milliseconds interval) override
  {
    polling_interval_ = interval;
  }

  [[nodiscard]] std::chrono::milliseconds GetPollingInterval() const override
  {
    return polling_interval_;
  }

  // Test helpers
  void SetState(DndState state)
  {
    const bool old_active = IsDndActive();
    current_state_ = state;
    const bool new_active = IsDndActive();

    if (old_active != new_active && on_dnd_change_)
    {
      on_dnd_change_(new_active);
    }
  }

  void TriggerCallback(bool is_active)
  {
    if (on_dnd_change_)
    {
      on_dnd_change_(is_active);
    }
  }

private:
  bool running_;
  DndState current_state_;
  std::chrono::milliseconds polling_interval_;
  std::function<void(bool)> on_dnd_change_;
};

// ─────────────────────────────────────────────────────────────────────────────
// DndStateToString Tests
// ─────────────────────────────────────────────────────────────────────────────

TEST(DndStateToStringTest, AllValues)
{
  EXPECT_STREQ(DndStateToString(DndState::NotPresent), "NotPresent");
  EXPECT_STREQ(DndStateToString(DndState::Busy), "Busy");
  EXPECT_STREQ(DndStateToString(DndState::FullScreenD3D), "FullScreenD3D");
  EXPECT_STREQ(DndStateToString(DndState::PresentationMode), "PresentationMode");
  EXPECT_STREQ(DndStateToString(DndState::FocusActive), "FocusActive");
  EXPECT_STREQ(DndStateToString(DndState::AcceptsNotifications), "AcceptsNotifications");
  EXPECT_STREQ(DndStateToString(DndState::QuietTime), "QuietTime");
  EXPECT_STREQ(DndStateToString(DndState::WindowsStoreApp), "WindowsStoreApp");
}

// ─────────────────────────────────────────────────────────────────────────────
// Mock DND Detector Tests
// ─────────────────────────────────────────────────────────────────────────────

class MockDndDetectorTest : public ::testing::Test
{
protected:
  MockDndDetector detector_;
};

TEST_F(MockDndDetectorTest, InitialState)
{
  EXPECT_FALSE(detector_.IsRunning());
  EXPECT_EQ(detector_.GetState(), DndState::AcceptsNotifications);
  EXPECT_FALSE(detector_.IsDndActive());
  EXPECT_EQ(detector_.GetPollingInterval(), 1000ms);
}

TEST_F(MockDndDetectorTest, StartAndStop)
{
  EXPECT_FALSE(detector_.IsRunning());

  detector_.Start();
  EXPECT_TRUE(detector_.IsRunning());

  detector_.Stop();
  EXPECT_FALSE(detector_.IsRunning());
}

TEST_F(MockDndDetectorTest, SetAndGetState)
{
  EXPECT_EQ(detector_.GetState(), DndState::AcceptsNotifications);

  detector_.SetState(DndState::Busy);
  EXPECT_EQ(detector_.GetState(), DndState::Busy);

  detector_.SetState(DndState::PresentationMode);
  EXPECT_EQ(detector_.GetState(), DndState::PresentationMode);
}

TEST_F(MockDndDetectorTest, IsDndActiveForEachState)
{
  // AcceptsNotifications is the only state where DND is NOT active
  detector_.SetState(DndState::AcceptsNotifications);
  EXPECT_FALSE(detector_.IsDndActive());

  // All other states should report DND as active
  detector_.SetState(DndState::NotPresent);
  EXPECT_TRUE(detector_.IsDndActive());

  detector_.SetState(DndState::Busy);
  EXPECT_TRUE(detector_.IsDndActive());

  detector_.SetState(DndState::FullScreenD3D);
  EXPECT_TRUE(detector_.IsDndActive());

  detector_.SetState(DndState::PresentationMode);
  EXPECT_TRUE(detector_.IsDndActive());

  detector_.SetState(DndState::FocusActive);
  EXPECT_TRUE(detector_.IsDndActive());

  detector_.SetState(DndState::QuietTime);
  EXPECT_TRUE(detector_.IsDndActive());

  detector_.SetState(DndState::WindowsStoreApp);
  EXPECT_TRUE(detector_.IsDndActive());
}

TEST_F(MockDndDetectorTest, CallbackTriggeredOnChange)
{
  std::atomic<int> callback_count{0};
  std::atomic<bool> last_value{false};

  detector_.SetOnDndChange(
      [&](bool is_active)
      {
        callback_count++;
        last_value = is_active;
      });

  // Start from AcceptsNotifications (DND inactive)
  EXPECT_EQ(callback_count, 0);

  // Change to Busy (DND active) - should trigger callback
  detector_.SetState(DndState::Busy);
  EXPECT_EQ(callback_count, 1);
  EXPECT_TRUE(last_value);

  // Change back to AcceptsNotifications - should trigger callback
  detector_.SetState(DndState::AcceptsNotifications);
  EXPECT_EQ(callback_count, 2);
  EXPECT_FALSE(last_value);
}

TEST_F(MockDndDetectorTest, CallbackNotTriggeredOnSameState)
{
  std::atomic<int> callback_count{0};

  detector_.SetOnDndChange([&](bool) { callback_count++; });

  // Start from AcceptsNotifications
  detector_.SetState(DndState::AcceptsNotifications);
  EXPECT_EQ(callback_count, 0);  // No change in DND active state

  // Change to Busy
  detector_.SetState(DndState::Busy);
  EXPECT_EQ(callback_count, 1);

  // Change to PresentationMode (both are DND active)
  detector_.SetState(DndState::PresentationMode);
  EXPECT_EQ(callback_count, 1);  // No change in DND active state

  // Change to FullScreenD3D (still DND active)
  detector_.SetState(DndState::FullScreenD3D);
  EXPECT_EQ(callback_count, 1);  // No change in DND active state
}

TEST_F(MockDndDetectorTest, PollingIntervalCanBeSet)
{
  EXPECT_EQ(detector_.GetPollingInterval(), 1000ms);

  detector_.SetPollingInterval(500ms);
  EXPECT_EQ(detector_.GetPollingInterval(), 500ms);

  detector_.SetPollingInterval(2000ms);
  EXPECT_EQ(detector_.GetPollingInterval(), 2000ms);
}

TEST_F(MockDndDetectorTest, NullCallbackHandled)
{
  // Set a null callback - should not crash
  detector_.SetOnDndChange(nullptr);

  // State changes should not crash even with null callback
  EXPECT_NO_THROW(detector_.SetState(DndState::Busy));
  EXPECT_NO_THROW(detector_.SetState(DndState::AcceptsNotifications));
}

TEST_F(MockDndDetectorTest, IsFullScreenDetectedForEachState)
{
  // These states should report full-screen detected
  detector_.SetState(DndState::Busy);
  EXPECT_TRUE(detector_.IsFullScreenDetected());

  detector_.SetState(DndState::FullScreenD3D);
  EXPECT_TRUE(detector_.IsFullScreenDetected());

  detector_.SetState(DndState::WindowsStoreApp);
  EXPECT_TRUE(detector_.IsFullScreenDetected());

  // These states should NOT report full-screen detected
  detector_.SetState(DndState::AcceptsNotifications);
  EXPECT_FALSE(detector_.IsFullScreenDetected());

  detector_.SetState(DndState::NotPresent);
  EXPECT_FALSE(detector_.IsFullScreenDetected());

  detector_.SetState(DndState::PresentationMode);
  EXPECT_FALSE(detector_.IsFullScreenDetected());

  detector_.SetState(DndState::FocusActive);
  EXPECT_FALSE(detector_.IsFullScreenDetected());

  detector_.SetState(DndState::QuietTime);
  EXPECT_FALSE(detector_.IsFullScreenDetected());
}

// ─────────────────────────────────────────────────────────────────────────────
// DndDetectorWin Tests (Windows-only)
// ─────────────────────────────────────────────────────────────────────────────

#ifdef _WIN32

/// Runs DndDetectorWin's poll thread with a fake state query, so the tests neither start the
/// Quiet Hours probe nor depend on the machine's DND setting.
class DndDetectorWinTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    detector_ = std::make_unique<DndDetectorWin>(
        [this]
        {
          ++queries_;
          return fake_state_.load();
        });
  }

  void TearDown() override
  {
    if (detector_ && detector_->IsRunning())
    {
      detector_->Stop();
    }
  }

  /// Waits up to two seconds for @p condition.
  template <typename Condition>
  static bool WaitFor(Condition condition)
  {
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!condition())
    {
      if (std::chrono::steady_clock::now() > deadline)
      {
        return false;
      }
      std::this_thread::sleep_for(5ms);
    }
    return true;
  }

  std::atomic<DndState> fake_state_{DndState::AcceptsNotifications};
  std::atomic<int> queries_{0};
  std::unique_ptr<IDndDetector> detector_;
};

TEST_F(DndDetectorWinTest, CreateDndDetector)
{
  auto detector = CreateDndDetector();
  ASSERT_NE(detector, nullptr);
}

TEST_F(DndDetectorWinTest, InitialState)
{
  ASSERT_NE(detector_, nullptr);
  EXPECT_FALSE(detector_->IsRunning());
  // State could be any valid value depending on system state
  auto state = detector_->GetState();
  EXPECT_TRUE(state == DndState::NotPresent || state == DndState::Busy ||
              state == DndState::FullScreenD3D || state == DndState::PresentationMode ||
              state == DndState::FocusActive || state == DndState::AcceptsNotifications ||
              state == DndState::QuietTime || state == DndState::WindowsStoreApp);
}

TEST_F(DndDetectorWinTest, StartAndStop)
{
  ASSERT_NE(detector_, nullptr);

  EXPECT_FALSE(detector_->IsRunning());

  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  detector_->Stop();
  EXPECT_FALSE(detector_->IsRunning());
}

TEST_F(DndDetectorWinTest, StartTwiceIsNoOp)
{
  ASSERT_NE(detector_, nullptr);

  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  // Starting again should not crash
  EXPECT_NO_THROW(detector_->Start());
  EXPECT_TRUE(detector_->IsRunning());

  detector_->Stop();
}

TEST_F(DndDetectorWinTest, StopWhenNotRunningIsNoOp)
{
  ASSERT_NE(detector_, nullptr);

  EXPECT_FALSE(detector_->IsRunning());

  // Stopping when not running should not crash
  EXPECT_NO_THROW(detector_->Stop());
  EXPECT_FALSE(detector_->IsRunning());
}

TEST_F(DndDetectorWinTest, GetStateReturnsValidEnum)
{
  ASSERT_NE(detector_, nullptr);

  auto state = detector_->GetState();

  // State should be a valid enum value
  EXPECT_TRUE(state == DndState::NotPresent || state == DndState::Busy ||
              state == DndState::FullScreenD3D || state == DndState::PresentationMode ||
              state == DndState::FocusActive || state == DndState::AcceptsNotifications ||
              state == DndState::QuietTime || state == DndState::WindowsStoreApp);
}

TEST_F(DndDetectorWinTest, IsDndActiveMatchesState)
{
  ASSERT_NE(detector_, nullptr);

  auto state = detector_->GetState();
  bool is_active = detector_->IsDndActive();

  // IsDndActive should return true for all states except AcceptsNotifications
  if (state == DndState::AcceptsNotifications)
  {
    EXPECT_FALSE(is_active);
  }
  else
  {
    EXPECT_TRUE(is_active);
  }
}

TEST_F(DndDetectorWinTest, IsFullScreenDetectedMatchesState)
{
  ASSERT_NE(detector_, nullptr);

  auto state = detector_->GetState();
  bool is_fullscreen = detector_->IsFullScreenDetected();

  // IsFullScreenDetected should return true for Busy, FullScreenD3D, WindowsStoreApp
  if (state == DndState::Busy || state == DndState::FullScreenD3D ||
      state == DndState::WindowsStoreApp)
  {
    EXPECT_TRUE(is_fullscreen);
  }
  else
  {
    EXPECT_FALSE(is_fullscreen);
  }
}

TEST_F(DndDetectorWinTest, CallbackCanBeSet)
{
  ASSERT_NE(detector_, nullptr);

  // Setting a callback should not crash
  EXPECT_NO_THROW(detector_->SetOnDndChange([](bool) {}));

  // Setting null callback should not crash
  EXPECT_NO_THROW(detector_->SetOnDndChange(nullptr));
}

TEST_F(DndDetectorWinTest, PollingIntervalCanBeSetAndGet)
{
  ASSERT_NE(detector_, nullptr);

  detector_->SetPollingInterval(500ms);
  EXPECT_EQ(detector_->GetPollingInterval(), 500ms);

  detector_->SetPollingInterval(2000ms);
  EXPECT_EQ(detector_->GetPollingInterval(), 2000ms);
}

TEST_F(DndDetectorWinTest, MonitorThreadStopsCleanly)
{
  ASSERT_NE(detector_, nullptr);

  detector_->SetPollingInterval(100ms);
  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  // Let it run for a bit
  std::this_thread::sleep_for(250ms);

  // Stop should complete without hanging
  auto start = std::chrono::steady_clock::now();
  detector_->Stop();
  auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_FALSE(detector_->IsRunning());
  // Stop should complete within reasonable time (< 1 second)
  EXPECT_LT(elapsed, 1s);
}

TEST_F(DndDetectorWinTest, DefaultPollingInterval)
{
  ASSERT_NE(detector_, nullptr);

  // Default polling interval should be 2 seconds
  EXPECT_EQ(detector_->GetPollingInterval(), 2000ms);
}

TEST_F(DndDetectorWinTest, StopWakesThePollThreadInsteadOfWaitingOutTheInterval)
{
  ASSERT_NE(detector_, nullptr);

  // Stop() runs on the UI thread, so it must not wait for the rest of a long interval.
  detector_->SetPollingInterval(30s);
  detector_->Start();
  std::this_thread::sleep_for(500ms);  // let the first poll finish and the thread wait

  const auto start = std::chrono::steady_clock::now();
  detector_->Stop();
  const auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_FALSE(detector_->IsRunning());
  EXPECT_LT(elapsed, 1s);
}

TEST_F(DndDetectorWinTest, StoppedDetectorReportsAcceptsNotifications)
{
  ASSERT_NE(detector_, nullptr);
  fake_state_ = DndState::FocusActive;

  detector_->Start();
  ASSERT_TRUE(WaitFor([this] { return detector_->IsDndActive(); }));
  detector_->Stop();

  EXPECT_EQ(detector_->GetState(), DndState::AcceptsNotifications);
  EXPECT_FALSE(detector_->IsDndActive());
}

TEST_F(DndDetectorWinTest, PollThreadCachesTheQueriedState)
{
  fake_state_ = DndState::FullScreenD3D;
  detector_->SetPollingInterval(10ms);

  detector_->Start();

  ASSERT_TRUE(WaitFor([this] { return detector_->GetState() == DndState::FullScreenD3D; }));
  EXPECT_TRUE(detector_->IsDndActive());
  EXPECT_TRUE(detector_->IsFullScreenDetected());
}

TEST_F(DndDetectorWinTest, CallbackReportsEachChangeOfTheActiveFlag)
{
  std::mutex mutex;
  std::vector<bool> changes;
  detector_->SetOnDndChange(
      [&](bool active)
      {
        std::lock_guard lock(mutex);
        changes.push_back(active);
      });
  const auto change_count = [&]
  {
    std::lock_guard lock(mutex);
    return changes.size();
  };
  detector_->SetPollingInterval(10ms);
  detector_->Start();
  ASSERT_TRUE(WaitFor([this] { return queries_.load() > 0; }));

  fake_state_ = DndState::QuietTime;
  ASSERT_TRUE(WaitFor([&] { return change_count() == 1; }));
  fake_state_ = DndState::PresentationMode;  // still active: no callback
  const int queries = queries_.load();
  ASSERT_TRUE(WaitFor([&] { return queries_.load() > queries + 2; }));
  fake_state_ = DndState::AcceptsNotifications;
  ASSERT_TRUE(WaitFor([&] { return change_count() == 2; }));

  std::lock_guard lock(mutex);
  EXPECT_THAT(changes, ::testing::ElementsAre(true, false));
}

TEST_F(DndDetectorWinTest, RestartedDetectorPollsAgain)
{
  detector_->SetPollingInterval(10ms);
  detector_->Start();
  ASSERT_TRUE(WaitFor([this] { return queries_.load() > 0; }));
  detector_->Stop();

  fake_state_ = DndState::FocusActive;
  detector_->Start();

  EXPECT_TRUE(WaitFor([this] { return detector_->GetState() == DndState::FocusActive; }));
}

TEST(DndDetectorWinSystemTest, RestartsAfterStopWithTheRealQueries)
{
  if (!testing::SystemTestsEnabled())
  {
    GTEST_SKIP() << "Starts the Quiet Hours probe; set " << testing::kSystemTestsVariable
                 << "=1 to run it";
  }
  auto detector = CreateDndDetector();

  // Each poll thread enters and leaves the COM apartment; nothing from the first thread's
  // apartment may be used by the second (a cached WinRT factory crashed here once).
  for (int run = 0; run < 2; ++run)
  {
    detector->Start();
    std::this_thread::sleep_for(300ms);
    detector->Stop();
    EXPECT_FALSE(detector->IsRunning());
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// Quiet Hours helpers (Windows-only)
// ─────────────────────────────────────────────────────────────────────────────

// Output of `readCloudDataSettings.exe enum -type:Windows.Data.DoNotDisturb.QuietHoursSettings`
// on Windows 11 24H2 with Do Not Disturb off.
constexpr const char* kQuietHoursOutputUnrestricted =
    "\r\n/type: windows.data.donotdisturb.quiethourssettings\r\n\r\n[\r\n"
    R"(    {"Data":{"isInitialized":true,"selectedProfile":"Microsoft.QuietHoursProfile.)"
    R"(Unrestricted","shouldShowSummaryToast":{"Data":{"value":false,"changeReason":0}}}} )"
    "\r\n]\r\n";

TEST(QuietHoursProfileTest, ParsesSelectedProfileFromProbeOutput)
{
  const auto profile = ParseQuietHoursSelectedProfile(kQuietHoursOutputUnrestricted);
  ASSERT_TRUE(profile.has_value());
  EXPECT_EQ(*profile, "Microsoft.QuietHoursProfile.Unrestricted");
}

TEST(QuietHoursProfileTest, ParseReturnsNulloptWithoutSelectedProfile)
{
  EXPECT_FALSE(ParseQuietHoursSelectedProfile("").has_value());
  EXPECT_FALSE(ParseQuietHoursSelectedProfile(R"({"Data":{"isInitialized":true}})").has_value());
}

TEST(QuietHoursProfileTest, ParseReturnsNulloptForUnterminatedValue)
{
  EXPECT_FALSE(
      ParseQuietHoursSelectedProfile(R"({"selectedProfile":"Microsoft.Quiet)").has_value());
}

TEST(QuietHoursProfileTest, OnlyNonEmptyRestrictedProfilesCountAsDnd)
{
  EXPECT_FALSE(IsQuietHoursProfileRestricted("Microsoft.QuietHoursProfile.Unrestricted"));
  EXPECT_FALSE(IsQuietHoursProfileRestricted(""));
  EXPECT_TRUE(IsQuietHoursProfileRestricted("Microsoft.QuietHoursProfile.PriorityOnly"));
  EXPECT_TRUE(IsQuietHoursProfileRestricted("Microsoft.QuietHoursProfile.AlarmsOnly"));
}

class QuietHoursProbeScheduleTest : public ::testing::Test
{
protected:
  using Blob = QuietHoursProbeSchedule::Blob;

  QuietHoursProbeSchedule schedule_;
  const QuietHoursProbeSchedule::Clock::time_point t0_{};
  const Blob blob_a_{0x43, 0x42, 0x01, 0x00, 0x0A};
  const Blob blob_b_{0x43, 0x42, 0x01, 0x00, 0x0B};
};

TEST_F(QuietHoursProbeScheduleTest, FirstProbeIsAlwaysDue)
{
  EXPECT_TRUE(schedule_.IsDue(blob_a_, t0_));
  EXPECT_TRUE(schedule_.IsDue(std::nullopt, t0_));
}

TEST_F(QuietHoursProbeScheduleTest, UnchangedValueWaitsForTheLongInterval)
{
  schedule_.RecordProbe(blob_a_, t0_);

  EXPECT_FALSE(schedule_.IsDue(blob_a_, t0_ + 1s));
  EXPECT_FALSE(schedule_.IsDue(blob_a_, t0_ + QuietHoursProbeSchedule::kUnchangedInterval - 1s));
  EXPECT_TRUE(schedule_.IsDue(blob_a_, t0_ + QuietHoursProbeSchedule::kUnchangedInterval));
}

TEST_F(QuietHoursProbeScheduleTest, ChangedValueIsDueImmediately)
{
  schedule_.RecordProbe(blob_a_, t0_);

  EXPECT_TRUE(schedule_.IsDue(blob_b_, t0_ + 1s));
}

TEST_F(QuietHoursProbeScheduleTest, UnreadableValueFallsBackToTheShortInterval)
{
  schedule_.RecordProbe(std::nullopt, t0_);

  EXPECT_FALSE(schedule_.IsDue(std::nullopt, t0_ + 1s));
  EXPECT_FALSE(
      schedule_.IsDue(std::nullopt, t0_ + QuietHoursProbeSchedule::kUnreadableInterval - 1s));
  EXPECT_TRUE(schedule_.IsDue(std::nullopt, t0_ + QuietHoursProbeSchedule::kUnreadableInterval));
}

TEST_F(QuietHoursProbeScheduleTest, ValueThatBecomesReadableIsDueImmediately)
{
  schedule_.RecordProbe(std::nullopt, t0_);

  EXPECT_TRUE(schedule_.IsDue(blob_a_, t0_ + 1s));
}

TEST_F(QuietHoursProbeScheduleTest, ValueThatBecomesUnreadableWaitsForTheShortInterval)
{
  schedule_.RecordProbe(blob_a_, t0_);

  EXPECT_FALSE(schedule_.IsDue(std::nullopt, t0_ + 1s));
  EXPECT_TRUE(schedule_.IsDue(std::nullopt, t0_ + QuietHoursProbeSchedule::kUnreadableInterval));
}

TEST_F(QuietHoursProbeScheduleTest, RecordingAProbeRestartsTheInterval)
{
  schedule_.RecordProbe(blob_a_, t0_);
  schedule_.RecordProbe(blob_b_, t0_ + 30s);

  EXPECT_FALSE(schedule_.IsDue(blob_b_, t0_ + QuietHoursProbeSchedule::kUnchangedInterval));
  EXPECT_TRUE(schedule_.IsDue(blob_b_, t0_ + 30s + QuietHoursProbeSchedule::kUnchangedInterval));
}

#endif  // _WIN32

}  // namespace
}  // namespace platform
}  // namespace blinkbreak
