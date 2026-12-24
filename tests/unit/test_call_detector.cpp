// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_call_detector.cpp
/// @brief Tests for CallDetectorWin with a fake query, and for reading Windows' record from
/// registry keys of the test's own.

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>

  #include <atomic>
  #include <chrono>
  #include <cstdint>
  #include <functional>
  #include <string>
  #include <thread>
  #include <vector>

  #include "platform/windows/call_detector_win.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;
using platform::CallDetectorWin;
using platform::DeviceApp;
using platform::ReadDeviceApps;
using ::testing::ElementsAre;
using ::testing::IsEmpty;
using ::testing::UnorderedElementsAre;

constexpr const wchar_t* kTestRoot = L"Software\\BlinkBreakTests";
constexpr std::uint64_t kBootTime = 1'000;
constexpr std::uint64_t kOldest = 100;
constexpr platform::DeviceUseTimes kTimes{.boot = kBootTime, .oldest = kOldest};

/// Gives every test a record of its own under HKEY_CURRENT_USER\Software\BlinkBreakTests, never
/// the real one, and deletes it afterwards.
class ReadDeviceAppsTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    root_ = std::wstring(kTestRoot) + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"_" +
            std::to_wstring(GetTickCount64());
  }

  void TearDown() override
  {
    RegDeleteTreeW(HKEY_CURRENT_USER, root_.c_str());
    // Removes the shared parent only once it is empty.
    RegDeleteKeyW(HKEY_CURRENT_USER, kTestRoot);
  }

  void WriteUse(const std::wstring& app, std::uint64_t start, std::uint64_t stop) const
  {
    const std::wstring key = root_ + L"\\" + app;
    ASSERT_EQ(RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), L"LastUsedTimeStart", REG_QWORD,
                              &start, sizeof(start)),
              ERROR_SUCCESS);
    ASSERT_EQ(RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), L"LastUsedTimeStop", REG_QWORD, &stop,
                              sizeof(stop)),
              ERROR_SUCCESS);
  }

  /// Reads the record as if it belonged to one device.
  [[nodiscard]] std::vector<DeviceApp> Read() const { return ReadDeviceApps({root_}, kTimes); }

  std::wstring root_;
};

TEST_F(ReadDeviceAppsTest, WithoutARecordThereAreNoApps)
{
  EXPECT_THAT(Read(), IsEmpty());
}

TEST_F(ReadDeviceAppsTest, AnAppThatStoppedIsNotInUse)
{
  WriteUse(L"Teams_8wekyb3d8bbwe", 2'000, 3'000);
  WriteUse(L"NonPackaged\\C:#Apps#zoom.exe", 2'000, 0);
  EXPECT_THAT(Read(), UnorderedElementsAre(DeviceApp{"Teams_8wekyb3d8bbwe", false},
                                           DeviceApp{"zoom.exe", true}))
      << "only the name of a program, because its path can hold the name of the user";
}

/// @test Or a power cut during a call would hold breaks back for good.
TEST_F(ReadDeviceAppsTest, AUseFromBeforeTheStartOfWindowsIsOver)
{
  WriteUse(L"Teams_8wekyb3d8bbwe", kBootTime - 1, 0);
  WriteUse(L"Zoom_8wekyb3d8bbwe", kBootTime, 0);
  EXPECT_THAT(Read(), UnorderedElementsAre(DeviceApp{"Teams_8wekyb3d8bbwe", false},
                                           DeviceApp{"Zoom_8wekyb3d8bbwe", true}));
}

TEST_F(ReadDeviceAppsTest, AnAppNobodyUsedForLongIsLeftOut)
{
  WriteUse(L"Teams_8wekyb3d8bbwe", kOldest - 1, kOldest);
  WriteUse(L"Zoom_8wekyb3d8bbwe", kOldest, kOldest + 1);
  EXPECT_THAT(Read(), ElementsAre(DeviceApp{"Zoom_8wekyb3d8bbwe", false}));
}

/// @test A PC that runs for longer than the list goes back can have a call that long, too.
TEST_F(ReadDeviceAppsTest, AnAppThatIsInUseIsNeverTooOld)
{
  WriteUse(L"Zoom_8wekyb3d8bbwe", kBootTime, 0);
  EXPECT_THAT(ReadDeviceApps({root_}, {.boot = kBootTime, .oldest = kBootTime + 1}),
              ElementsAre(DeviceApp{"Zoom_8wekyb3d8bbwe", true}));
}

/// @test Some apps have a new folder for each version, and most use both devices.
TEST_F(ReadDeviceAppsTest, AnAppIsListedOnce)
{
  const std::wstring microphone = root_ + L"\\microphone";
  const std::wstring camera = root_ + L"\\webcam";
  WriteUse(L"microphone\\NonPackaged\\C:#app-1.0#Element.exe", 2'000, 3'000);
  WriteUse(L"microphone\\NonPackaged\\C:#app-1.1#element.exe", 2'000, 3'000);
  WriteUse(L"webcam\\NonPackaged\\C:#app-1.1#Element.exe", 2'000, 0);
  WriteUse(L"webcam\\NonPackaged\\C:#app-1.2#Element.exe", 2'000, 3'000);

  const auto apps = ReadDeviceApps({microphone, camera}, kTimes);

  ASSERT_EQ(apps.size(), 1);
  EXPECT_TRUE(apps[0].in_use);
}

/// @test An app that was only asked for permission has a key without times.
TEST_F(ReadDeviceAppsTest, AnAppThatNeverUsedADeviceIsLeftOut)
{
  const std::wstring key = root_ + L"\\Mail_8wekyb3d8bbwe";
  ASSERT_EQ(
      RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), L"Value", REG_SZ, L"Allow", sizeof(L"Allow")),
      ERROR_SUCCESS);
  EXPECT_THAT(Read(), IsEmpty());
}

bool WaitFor(const std::function<bool()>& done)
{
  const auto deadline = std::chrono::steady_clock::now() + 10s;
  while (!done())
  {
    if (std::chrono::steady_clock::now() > deadline)
    {
      return false;
    }
    std::this_thread::sleep_for(1ms);
  }
  return true;
}

/// Uses the same keys as the tests for reading the record.
class RegistryWatcherTest : public ReadDeviceAppsTest
{
protected:
  static bool IsSet(const platform::RegistryWatcher& watcher, DWORD wait_ms)
  {
    return WaitForSingleObject(watcher.Event(), wait_ms) == WAIT_OBJECT_0;
  }

  /// Windows remembers a change that comes before the next Arm(), and reports it then.
  static bool ArmUntilQuiet(platform::RegistryWatcher& watcher)
  {
    for (int i = 0; i < 10; ++i)
    {
      if (!watcher.Arm())
      {
        return false;
      }
      if (!IsSet(watcher, 50))
      {
        return true;
      }
    }
    return false;
  }
};

TEST_F(RegistryWatcherTest, ReportsAChange)
{
  WriteUse(L"NonPackaged\\C:#zoom.exe", 1, 2);
  platform::RegistryWatcher watcher(root_);
  ASSERT_TRUE(watcher.Arm());
  EXPECT_FALSE(IsSet(watcher, 50));

  WriteUse(L"NonPackaged\\C:#zoom.exe", 3, 0);
  EXPECT_TRUE(IsSet(watcher, 5000)) << "a value two keys further down";

  EXPECT_TRUE(ArmUntilQuiet(watcher)) << "nothing has changed since";
  ASSERT_TRUE(watcher.Arm()) << "still waiting for a change";
  WriteUse(L"NewApp", 4, 0);
  EXPECT_TRUE(IsSet(watcher, 5000));
}

TEST_F(RegistryWatcherTest, WaitsForAKeyThatIsNotThere)
{
  platform::RegistryWatcher watcher(root_);
  EXPECT_FALSE(watcher.Arm());

  WriteUse(L"zoom", 1, 2);
  EXPECT_TRUE(watcher.Arm());

  ASSERT_EQ(RegDeleteTreeW(HKEY_CURRENT_USER, root_.c_str()), ERROR_SUCCESS);
  EXPECT_TRUE(IsSet(watcher, 5000));
  EXPECT_FALSE(watcher.Arm());

  WriteUse(L"zoom", 1, 2);
  EXPECT_TRUE(watcher.Arm()) << "a new key with the same name";
}

/// @test Reading the record costs time, so the detector must not do it while nothing changes.
TEST_F(RegistryWatcherTest, TheDetectorReadsTheRecordOnlyWhenItChanges)
{
  WriteUse(L"zoom", 1, 2);
  std::atomic<int> polls{0};
  CallDetectorWin detector(
      [&]
      {
        ++polls;
        return Read();
      },
      5ms, root_);
  detector.Start();
  ASSERT_TRUE(WaitFor([&] { return polls == 1; }));
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(polls, 1);

  WriteUse(L"zoom", kBootTime, 0);
  EXPECT_TRUE(WaitFor([&] { return detector.IsInCall(); }));
  WriteUse(L"zoom", kBootTime, kBootTime + 1);
  EXPECT_TRUE(WaitFor([&] { return !detector.IsInCall(); }));
}

class CallDetectorWinTest : public ::testing::Test
{
protected:
  // Declared first: the detector's thread reads them.
  std::atomic<bool> in_use_{false};  ///< Whether zoom.exe is in use; obs64.exe always is.
  std::atomic<int> polls_{0};
  CallDetectorWin detector_{[this]() -> std::vector<DeviceApp>
                            {
                              ++polls_;
                              return {{"obs64.exe", true}, {"zoom.exe", in_use_}};
                            },
                            5ms};
};

TEST_F(CallDetectorWinTest, FollowsTheRecord)
{
  detector_.SetIgnoredApps({"obs64.exe"});
  EXPECT_FALSE(detector_.IsRunning());
  detector_.Start();
  EXPECT_TRUE(detector_.IsRunning());
  ASSERT_TRUE(WaitFor([&] { return polls_ > 1; }));
  EXPECT_FALSE(detector_.IsInCall());

  in_use_ = true;
  EXPECT_TRUE(WaitFor([&] { return detector_.IsInCall(); }));
  in_use_ = false;
  EXPECT_TRUE(WaitFor([&] { return !detector_.IsInCall(); }));
}

TEST_F(CallDetectorWinTest, IgnoringAnAppEndsItsCallAtOnce)
{
  detector_.Start();
  ASSERT_TRUE(WaitFor([&] { return detector_.IsInCall(); }));
  EXPECT_THAT(detector_.GetApps(),
              ElementsAre(DeviceApp{"obs64.exe", true}, DeviceApp{"zoom.exe", false}));

  detector_.SetIgnoredApps({"OBS64.exe"});
  EXPECT_FALSE(detector_.IsInCall());
  EXPECT_EQ(detector_.GetApps().size(), 2) << "the list has the ignored apps too";

  in_use_ = true;
  EXPECT_TRUE(WaitFor([&] { return detector_.IsInCall(); })) << "another app still counts";
  in_use_ = false;
  EXPECT_TRUE(WaitFor([&] { return !detector_.IsInCall(); }));

  detector_.SetIgnoredApps({});
  EXPECT_TRUE(detector_.IsInCall());
}

TEST_F(CallDetectorWinTest, AStoppedDetectorKnowsOfNoCall)
{
  in_use_ = true;
  detector_.Start();
  detector_.Start();
  ASSERT_TRUE(WaitFor([&] { return detector_.IsInCall(); }));

  detector_.Stop();
  EXPECT_FALSE(detector_.IsRunning());
  EXPECT_FALSE(detector_.IsInCall());
  detector_.SetIgnoredApps({"zoom.exe"});
  EXPECT_FALSE(detector_.IsInCall()) << "obs64.exe was in use when it stopped";
  const int polls = polls_;
  std::this_thread::sleep_for(30ms);
  EXPECT_EQ(polls_, polls);

  detector_.Start();
  EXPECT_TRUE(WaitFor([&] { return detector_.IsInCall(); })) << "it can start again";
}

/// @test Stopping must not wait for the next poll, or closing the app would hang for that long.
TEST(CallDetectorWinStopTest, StopDoesNotWaitForTheNextPoll)
{
  std::atomic<int> polls{0};
  CallDetectorWin detector(
      [&polls]() -> std::vector<DeviceApp>
      {
        ++polls;
        return {};
      },
      1h);
  detector.Start();
  while (polls == 0)
  {
    std::this_thread::sleep_for(1ms);
  }
  const auto begin = std::chrono::steady_clock::now();
  detector.Stop();
  EXPECT_LT(std::chrono::steady_clock::now() - begin, 5s);
}

/// @test The real record, which may show a call: someone may be in one.
TEST(CallDetectorWinStopTest, TheRealQueryRuns)
{
  auto detector = platform::CreateCallDetector();
  detector->Start();
  EXPECT_TRUE(detector->IsRunning());
  detector->Stop();
  EXPECT_FALSE(detector->IsInCall());
}

}  // namespace
}  // namespace blinkbreak

#endif  // _WIN32
