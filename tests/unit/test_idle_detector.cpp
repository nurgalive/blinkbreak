// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_idle_detector.cpp
/// @brief Unit tests for IIdleDetector interface and implementations.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"

#ifdef _WIN32
  #include "platform/windows/idle_detector_win.hpp"
#endif

namespace blinkbreak
{
namespace platform
{
namespace
{

using namespace std::chrono_literals;

// ─────────────────────────────────────────────────────────────────────────────
// Mock Idle Detector for testing callback behavior
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Mock idle detector for testing interface behavior.
class MockIdleDetector : public IIdleDetector
{
public:
  MockIdleDetector() : running_(false), is_idle_(false), threshold_(300s), simulated_idle_time_(0ms)
  {
  }

  void Start() override { running_ = true; }

  void Stop() override { running_ = false; }

  [[nodiscard]] bool IsRunning() const override { return running_; }

  [[nodiscard]] std::chrono::milliseconds GetIdleTime() const override
  {
    return simulated_idle_time_;
  }

  [[nodiscard]] std::chrono::milliseconds GetLockedTime() override { return 0ms; }

  void SetUserPresent(bool /*present*/) override {}

  [[nodiscard]] bool IsIdle() const override { return is_idle_; }

  void SetIdleThreshold(std::chrono::seconds threshold) override { threshold_ = threshold; }

  [[nodiscard]] std::chrono::seconds GetIdleThreshold() const override { return threshold_; }

  void SetOnIdle(std::function<void()> callback) override { on_idle_ = std::move(callback); }

  void SetOnActive(std::function<void()> callback) override { on_active_ = std::move(callback); }

  // Test helpers
  void SimulateIdleTime(std::chrono::milliseconds time) { simulated_idle_time_ = time; }

  void TriggerIdleCallback()
  {
    is_idle_ = true;
    if (on_idle_)
    {
      on_idle_();
    }
  }

  void TriggerActiveCallback()
  {
    is_idle_ = false;
    if (on_active_)
    {
      on_active_();
    }
  }

private:
  bool running_;
  bool is_idle_;
  std::chrono::seconds threshold_;
  std::chrono::milliseconds simulated_idle_time_;
  std::function<void()> on_idle_;
  std::function<void()> on_active_;
};

// ─────────────────────────────────────────────────────────────────────────────
// Mock Idle Detector Tests
// ─────────────────────────────────────────────────────────────────────────────

class MockIdleDetectorTest : public ::testing::Test
{
protected:
  MockIdleDetector detector_;
};

TEST_F(MockIdleDetectorTest, InitialState)
{
  EXPECT_FALSE(detector_.IsRunning());
  EXPECT_FALSE(detector_.IsIdle());
  EXPECT_EQ(detector_.GetIdleTime(), 0ms);
  EXPECT_EQ(detector_.GetIdleThreshold(), 300s);  // Default 5 minutes
}

TEST_F(MockIdleDetectorTest, StartAndStop)
{
  EXPECT_FALSE(detector_.IsRunning());

  detector_.Start();
  EXPECT_TRUE(detector_.IsRunning());

  detector_.Stop();
  EXPECT_FALSE(detector_.IsRunning());
}

TEST_F(MockIdleDetectorTest, SetAndGetThreshold)
{
  detector_.SetIdleThreshold(120s);
  EXPECT_EQ(detector_.GetIdleThreshold(), 120s);

  detector_.SetIdleThreshold(600s);
  EXPECT_EQ(detector_.GetIdleThreshold(), 600s);
}

TEST_F(MockIdleDetectorTest, SimulatedIdleTime)
{
  detector_.SimulateIdleTime(5000ms);
  EXPECT_EQ(detector_.GetIdleTime(), 5000ms);

  detector_.SimulateIdleTime(0ms);
  EXPECT_EQ(detector_.GetIdleTime(), 0ms);
}

TEST_F(MockIdleDetectorTest, IdleCallbackTriggered)
{
  bool idle_called = false;
  detector_.SetOnIdle([&idle_called]() { idle_called = true; });

  EXPECT_FALSE(idle_called);
  detector_.TriggerIdleCallback();
  EXPECT_TRUE(idle_called);
  EXPECT_TRUE(detector_.IsIdle());
}

TEST_F(MockIdleDetectorTest, ActiveCallbackTriggered)
{
  bool active_called = false;
  detector_.SetOnActive([&active_called]() { active_called = true; });

  // First set to idle
  detector_.TriggerIdleCallback();
  EXPECT_TRUE(detector_.IsIdle());

  // Then trigger active
  EXPECT_FALSE(active_called);
  detector_.TriggerActiveCallback();
  EXPECT_TRUE(active_called);
  EXPECT_FALSE(detector_.IsIdle());
}

TEST_F(MockIdleDetectorTest, CallbacksCanBeChanged)
{
  int callback_count = 0;

  detector_.SetOnIdle([&callback_count]() { callback_count = 1; });
  detector_.TriggerIdleCallback();
  EXPECT_EQ(callback_count, 1);

  detector_.SetOnIdle([&callback_count]() { callback_count = 2; });
  detector_.TriggerIdleCallback();
  EXPECT_EQ(callback_count, 2);
}

TEST_F(MockIdleDetectorTest, NullCallbacksAreHandled)
{
  // Should not crash when callbacks are not set
  detector_.TriggerIdleCallback();
  detector_.TriggerActiveCallback();
}

// ─────────────────────────────────────────────────────────────────────────────
// Windows Idle Detector Tests (with a fake for the last input, unless a test says otherwise)
// ─────────────────────────────────────────────────────────────────────────────

#ifdef _WIN32

class IdleDetectorWinTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    detector_ = std::make_unique<IdleDetectorWin>(
        [this]() -> std::optional<IdleDetectorWin::InputTicks>
        {
          if (query_fails_)
          {
            return std::nullopt;
          }
          return IdleDetectorWin::InputTicks{.last_input = last_input_, .now = now_};
        },
        [this]
        {
          ++polls_;
          return locked_.load();
        });
  }

  /// Waits until the monitor thread has seen the current state of the fakes.
  bool WaitForPoll()
  {
    // The first of the two can have started before the fakes changed.
    const int seen = polls_;
    const bool polled = WaitFor([&] { return polls_ >= seen + 2; });
    // The fake counts a poll that still has to read the ticks. It holds the detector's lock until
    // then, so any call that takes the lock waits for it.
    static_cast<void>(detector_->GetIdleThreshold());
    return polled;
  }

  /// Waits until the monitor thread, which polls every 500 ms, has done what @p done checks.
  static bool WaitFor(const std::function<bool()>& done)
  {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!done())
    {
      if (std::chrono::steady_clock::now() > deadline)
      {
        return false;
      }
      std::this_thread::sleep_for(5ms);
    }
    return true;
  }

  // The Windows tick count, in milliseconds. Declared first: the detector's thread reads them.
  std::atomic<std::uint32_t> last_input_{1'000'000};
  std::atomic<std::uint32_t> now_{1'000'000};
  std::atomic<bool> query_fails_{false};
  std::atomic<bool> locked_{false};
  std::atomic<int> polls_{0};
  std::unique_ptr<IIdleDetector> detector_;
};

TEST_F(IdleDetectorWinTest, CreateIdleDetector)
{
  auto detector = CreateIdleDetector();
  ASSERT_NE(detector, nullptr);
  EXPECT_FALSE(detector->IsRunning());
}

TEST_F(IdleDetectorWinTest, InitialState)
{
  EXPECT_FALSE(detector_->IsRunning());
  EXPECT_FALSE(detector_->IsIdle());
  // Default threshold should be 5 minutes
  EXPECT_EQ(detector_->GetIdleThreshold(), 300s);
}

TEST_F(IdleDetectorWinTest, StartAndStop)
{
  EXPECT_FALSE(detector_->IsRunning());

  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  detector_->Stop();
  EXPECT_FALSE(detector_->IsRunning());
}

TEST_F(IdleDetectorWinTest, StartTwiceIsNoOp)
{
  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  // Starting again should be safe
  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  detector_->Stop();
  EXPECT_FALSE(detector_->IsRunning());
}

TEST_F(IdleDetectorWinTest, StopWhenNotRunningIsNoOp)
{
  EXPECT_FALSE(detector_->IsRunning());

  // Stopping when not running should be safe
  detector_->Stop();
  EXPECT_FALSE(detector_->IsRunning());
}

TEST_F(IdleDetectorWinTest, SetAndGetThreshold)
{
  detector_->SetIdleThreshold(60s);
  EXPECT_EQ(detector_->GetIdleThreshold(), 60s);

  detector_->SetIdleThreshold(120s);
  EXPECT_EQ(detector_->GetIdleThreshold(), 120s);

  // Zero threshold
  detector_->SetIdleThreshold(0s);
  EXPECT_EQ(detector_->GetIdleThreshold(), 0s);
}

/// @test The real query, which gives any idle time: someone may be using the computer.
TEST_F(IdleDetectorWinTest, RealIdleTimeIsNotNegative)
{
  EXPECT_GE(CreateIdleDetector()->GetIdleTime(), 0ms);
}

TEST_F(IdleDetectorWinTest, IdleTimeGrowsUntilTheNextInput)
{
  EXPECT_EQ(detector_->GetIdleTime(), 0ms);
  now_ += 50;
  EXPECT_EQ(detector_->GetIdleTime(), 50ms);
  now_ += 300'000;
  EXPECT_EQ(detector_->GetIdleTime(), 300'050ms);

  last_input_ = now_.load();
  EXPECT_EQ(detector_->GetIdleTime(), 0ms);
}

/// @test The Windows tick count begins again at zero after 49.7 days.
TEST_F(IdleDetectorWinTest, IdleTimeIsRightWhenTheTickCountStartsAgain)
{
  last_input_ = 0xFFFF'FF00;
  now_ = 0x0000'0100;
  EXPECT_EQ(detector_->GetIdleTime(), 512ms);
}

TEST_F(IdleDetectorWinTest, UserCountsAsActiveWhenTheQueryFails)
{
  now_ += 300'000;
  query_fails_ = true;
  EXPECT_EQ(detector_->GetIdleTime(), 0ms);
}

TEST_F(IdleDetectorWinTest, IsIdleWithHighThreshold)
{
  // Just below the threshold
  detector_->SetIdleThreshold(3600s);  // 1 hour
  now_ += 3'599'999;
  detector_->Start();

  // Give the monitor thread a chance to start
  std::this_thread::sleep_for(100ms);

  EXPECT_FALSE(detector_->IsIdle());

  detector_->Stop();
}

TEST_F(IdleDetectorWinTest, CallbacksCanBeSet)
{
  std::atomic<bool> idle_called{false};
  std::atomic<bool> active_called{false};

  detector_->SetOnIdle([&idle_called]() { idle_called.store(true); });

  detector_->SetOnActive([&active_called]() { active_called.store(true); });

  // Start and immediately stop - callbacks should not fire
  // because we haven't reached idle threshold
  detector_->SetIdleThreshold(24h);
  detector_->Start();
  std::this_thread::sleep_for(100ms);
  detector_->Stop();

  // With default threshold of 5 minutes, should not have gone idle
  EXPECT_FALSE(idle_called.load());
}

TEST_F(IdleDetectorWinTest, MonitorThreadStopsCleanly)
{
  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());

  // Let the thread run for a bit
  std::this_thread::sleep_for(200ms);

  // Stop should join the thread cleanly
  detector_->Stop();
  EXPECT_FALSE(detector_->IsRunning());

  // Should be able to start again
  detector_->Start();
  EXPECT_TRUE(detector_->IsRunning());
  detector_->Stop();
}

TEST_F(IdleDetectorWinTest, ReportsWhenTheUserLeavesAndComesBack)
{
  std::atomic<int> idle_calls{0};
  std::atomic<int> active_calls{0};
  detector_->SetOnIdle([&idle_calls]() { ++idle_calls; });
  detector_->SetOnActive([&active_calls]() { ++active_calls; });
  detector_->SetIdleThreshold(60s);
  now_ += 60'000;

  detector_->Start();
  EXPECT_TRUE(WaitFor([&] { return idle_calls > 0; }));
  EXPECT_TRUE(detector_->IsIdle());

  last_input_ = now_.load();
  EXPECT_TRUE(WaitFor([&] { return active_calls > 0; }));
  EXPECT_FALSE(detector_->IsIdle());

  detector_->Stop();
  EXPECT_EQ(idle_calls, 1);
  EXPECT_EQ(active_calls, 1);
}

TEST_F(IdleDetectorWinTest, LockingThePcReportsTheUserAsIdleAtOnce)
{
  std::atomic<int> idle_calls{0};
  std::atomic<int> active_calls{0};
  detector_->SetOnIdle([&idle_calls]() { ++idle_calls; });
  detector_->SetOnActive([&active_calls]() { ++active_calls; });
  detector_->Start();
  ASSERT_TRUE(WaitForPoll());
  EXPECT_FALSE(detector_->IsIdle());

  locked_ = true;
  EXPECT_TRUE(WaitFor([&] { return idle_calls > 0; }));
  EXPECT_TRUE(detector_->IsIdle());

  locked_ = false;
  EXPECT_TRUE(WaitFor([&] { return active_calls > 0; }));
  EXPECT_FALSE(detector_->IsIdle());
  EXPECT_EQ(detector_->GetLockedTime(), 0ms);

  detector_->Stop();
  EXPECT_EQ(idle_calls, 1);
  EXPECT_EQ(active_calls, 1);
}

TEST_F(IdleDetectorWinTest, InputOnTheLockScreenIsNotComingBack)
{
  detector_->Start();
  locked_ = true;
  ASSERT_TRUE(WaitFor([&] { return detector_->IsIdle(); }));

  now_ += 60'000;
  last_input_ = now_.load();
  now_ += 1'000;
  ASSERT_TRUE(WaitForPoll());

  EXPECT_TRUE(detector_->IsIdle());
  EXPECT_EQ(detector_->GetLockedTime(), 61s);
  EXPECT_EQ(detector_->GetIdleTime(), 61s);
}

/// @test Signing in with a camera needs no input, so the last one can be long ago.
TEST_F(IdleDetectorWinTest, UnlockingWithoutInputIsComingBack)
{
  detector_->SetIdleThreshold(60s);
  detector_->Start();
  locked_ = true;
  ASSERT_TRUE(WaitFor([&] { return detector_->IsIdle(); }));
  now_ += 3'600'000;

  locked_ = false;
  ASSERT_TRUE(WaitFor([&] { return !detector_->IsIdle(); }));
  EXPECT_EQ(detector_->GetIdleTime(), 0ms);

  now_ += 59'000;
  EXPECT_EQ(detector_->GetIdleTime(), 59s);
  now_ += 1'000;
  EXPECT_TRUE(WaitFor([&] { return detector_->IsIdle(); })) << "nobody is there after all";
}

/// @test Closing the lid locks the PC and puts it to sleep before the next poll.
TEST_F(IdleDetectorWinTest, LockedTimeCountsTheSleepThatStartedWithTheLock)
{
  detector_->Start();
  ASSERT_TRUE(WaitForPoll());

  locked_ = true;
  now_ += 600'000;
  last_input_ = now_.load();  // The key that woke the PC.

  EXPECT_EQ(detector_->GetLockedTime(), 600s) << "without waiting for the next poll";
  EXPECT_EQ(detector_->GetIdleTime(), 600s);
  EXPECT_TRUE(WaitFor([&] { return detector_->IsIdle(); }));
  EXPECT_EQ(detector_->GetLockedTime(), 600s);
}

TEST_F(IdleDetectorWinTest, AStoppedDetectorKnowsOfNoLock)
{
  detector_->Start();
  locked_ = true;
  ASSERT_TRUE(WaitFor([&] { return detector_->IsIdle(); }));
  now_ += 60'000;
  EXPECT_EQ(detector_->GetLockedTime(), 60s);

  detector_->Stop();
  EXPECT_EQ(detector_->GetLockedTime(), 0ms);
}

/// @test Someone who only listens in a call gives no input for an hour.
TEST_F(IdleDetectorWinTest, UserWhoIsPresentIsNotIdleWithoutInput)
{
  detector_->SetIdleThreshold(60s);
  detector_->SetUserPresent(true);
  detector_->Start();
  now_ += 3'600'000;
  ASSERT_TRUE(WaitForPoll());
  EXPECT_FALSE(detector_->IsIdle());
  EXPECT_EQ(detector_->GetIdleTime(), 0ms);

  detector_->SetUserPresent(false);
  EXPECT_EQ(detector_->GetIdleTime(), 0ms) << "counts from the end of the call";
  now_ += 59'000;
  EXPECT_EQ(detector_->GetIdleTime(), 59s);
  now_ += 1'000;
  EXPECT_TRUE(WaitFor([&] { return detector_->IsIdle(); }));
}

TEST_F(IdleDetectorWinTest, LockingThePcEndsBeingPresent)
{
  detector_->SetUserPresent(true);
  detector_->Start();
  ASSERT_TRUE(WaitForPoll());

  locked_ = true;
  EXPECT_TRUE(WaitFor([&] { return detector_->IsIdle(); }));
  now_ += 60'000;
  EXPECT_EQ(detector_->GetIdleTime(), 60s);

  locked_ = false;
  EXPECT_TRUE(WaitFor([&] { return !detector_->IsIdle(); }));
}

#endif  // _WIN32

}  // namespace
}  // namespace platform
}  // namespace blinkbreak
