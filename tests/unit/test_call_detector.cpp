// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_call_detector.cpp
/// @brief Tests for CallDetectorWin with a fake query, and for reading Windows' record from
/// registry keys of the test's own.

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
  #include <optional>
  #include <string>
  #include <thread>

  #include "platform/windows/call_detector_win.hpp"

namespace blinkbreak
{
namespace
{

using namespace std::chrono_literals;
using platform::CallDetectorWin;
using platform::FindDeviceUser;

constexpr const wchar_t* kTestRoot = L"Software\\BlinkBreakTests";
constexpr std::uint64_t kBootTime = 1'000;

/// Gives every test a record of its own under HKEY_CURRENT_USER\Software\BlinkBreakTests, never
/// the real one, and deletes it afterwards.
class FindDeviceUserTest : public ::testing::Test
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

  std::wstring root_;
};

TEST_F(FindDeviceUserTest, NobodyUsesADeviceWithoutARecord)
{
  EXPECT_EQ(FindDeviceUser(root_, kBootTime), std::nullopt);
}

TEST_F(FindDeviceUserTest, AnAppThatStoppedDoesNotCount)
{
  WriteUse(L"Teams_8wekyb3d8bbwe", 2'000, 3'000);
  WriteUse(L"NonPackaged\\C:#Apps#zoom.exe", 2'000, 3'000);
  EXPECT_EQ(FindDeviceUser(root_, kBootTime), std::nullopt);
}

TEST_F(FindDeviceUserTest, FindsAnAppFromTheStore)
{
  WriteUse(L"Camera_8wekyb3d8bbwe", 2'000, 3'000);
  WriteUse(L"Teams_8wekyb3d8bbwe", 2'000, 0);
  EXPECT_EQ(FindDeviceUser(root_, kBootTime), "Teams_8wekyb3d8bbwe");
}

/// @test Only the name of the program, because its path can hold the name of the user.
TEST_F(FindDeviceUserTest, FindsADesktopApp)
{
  WriteUse(L"NonPackaged\\C:#Apps#firefox.exe", 2'000, 3'000);
  WriteUse(L"NonPackaged\\C:#Apps#zoom.exe", 2'000, 0);
  WriteUse(L"Teams_8wekyb3d8bbwe", 2'000, 3'000);
  EXPECT_EQ(FindDeviceUser(root_, kBootTime), "zoom.exe");
}

/// @test Or a power cut during a call would hold breaks back for good.
TEST_F(FindDeviceUserTest, AUseFromBeforeTheStartOfWindowsDoesNotCount)
{
  WriteUse(L"Teams_8wekyb3d8bbwe", 999, 0);
  EXPECT_EQ(FindDeviceUser(root_, kBootTime), std::nullopt);
}

class CallDetectorWinTest : public ::testing::Test
{
protected:
  static bool WaitFor(const std::function<bool()>& done)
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

  // Declared first: the detector's thread reads them.
  std::atomic<bool> in_use_{false};
  std::atomic<int> polls_{0};
  CallDetectorWin detector_{[this]() -> std::optional<std::string>
                            {
                              ++polls_;
                              return in_use_ ? std::optional<std::string>("zoom.exe")
                                             : std::nullopt;
                            },
                            5ms};
};

TEST_F(CallDetectorWinTest, FollowsTheRecord)
{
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

TEST_F(CallDetectorWinTest, AStoppedDetectorKnowsOfNoCall)
{
  in_use_ = true;
  detector_.Start();
  detector_.Start();
  ASSERT_TRUE(WaitFor([&] { return detector_.IsInCall(); }));

  detector_.Stop();
  EXPECT_FALSE(detector_.IsRunning());
  EXPECT_FALSE(detector_.IsInCall());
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
      [&polls]() -> std::optional<std::string>
      {
        ++polls;
        return std::nullopt;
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
