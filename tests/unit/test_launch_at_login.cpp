// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_launch_at_login.cpp
/// @brief Tests for LaunchAtLoginWin against registry keys of the test's own.

#include <gtest/gtest.h>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>

  #include <array>
  #include <optional>
  #include <string>

  #include "platform/windows/launch_at_login_win.hpp"

namespace blinkbreak
{
namespace
{

using platform::LaunchAtLoginKeys;
using platform::LaunchAtLoginWin;

constexpr const wchar_t* kTestRoot = L"Software\\BlinkBreakTests";

/// Gives every test its own keys under HKEY_CURRENT_USER\Software\BlinkBreakTests, never the real
/// Run key, and deletes them afterwards.
class LaunchAtLoginWinTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    root_ = std::wstring(kTestRoot) + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"_" +
            std::to_wstring(GetTickCount64());
    keys_.run = root_ + L"\\Run";
    keys_.approved = root_ + L"\\StartupApproved";
    keys_.value_name = L"BlinkBreak";
  }

  void TearDown() override
  {
    RegDeleteTreeW(HKEY_CURRENT_USER, root_.c_str());
    // Removes the shared parent only once it is empty.
    RegDeleteKeyW(HKEY_CURRENT_USER, kTestRoot);
  }

  [[nodiscard]] LaunchAtLoginWin Make() const
  {
    return LaunchAtLoginWin(keys_, L"C:\\Program Files\\BlinkBreak\\blinkbreak.exe");
  }

  [[nodiscard]] std::optional<std::wstring> ReadRunValue() const
  {
    std::array<wchar_t, 512> data{};
    DWORD size = static_cast<DWORD>(data.size() * sizeof(wchar_t));
    if (RegGetValueW(HKEY_CURRENT_USER, keys_.run.c_str(), keys_.value_name.c_str(), RRF_RT_REG_SZ,
                     nullptr, data.data(), &size) != ERROR_SUCCESS)
    {
      return std::nullopt;
    }
    return std::wstring(data.data());
  }

  [[nodiscard]] bool HasApprovedValue() const
  {
    return RegGetValueW(HKEY_CURRENT_USER, keys_.approved.c_str(), keys_.value_name.c_str(),
                        RRF_RT_ANY, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
  }

  /// Writes the mark Task Manager leaves: a flag byte, three zero bytes and a FILETIME.
  void WriteApprovedFlag(BYTE flag) const
  {
    const std::array<BYTE, 12> data{flag, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8};
    ASSERT_EQ(RegSetKeyValueW(HKEY_CURRENT_USER, keys_.approved.c_str(), keys_.value_name.c_str(),
                              REG_BINARY, data.data(), static_cast<DWORD>(data.size())),
              ERROR_SUCCESS);
  }

  std::wstring root_;
  LaunchAtLoginKeys keys_;
};

TEST_F(LaunchAtLoginWinTest, IsOffWithoutARunValue)
{
  EXPECT_FALSE(Make().IsEnabled());
}

TEST_F(LaunchAtLoginWinTest, TurningOnWritesTheQuotedExecutablePath)
{
  auto launch = Make();

  ASSERT_TRUE(launch.SetEnabled(true));

  EXPECT_TRUE(launch.IsEnabled());
  EXPECT_EQ(ReadRunValue(), L"\"C:\\Program Files\\BlinkBreak\\blinkbreak.exe\"");
}

TEST_F(LaunchAtLoginWinTest, TurningOffRemovesTheRunValue)
{
  auto launch = Make();
  ASSERT_TRUE(launch.SetEnabled(true));

  ASSERT_TRUE(launch.SetEnabled(false));

  EXPECT_FALSE(launch.IsEnabled());
  EXPECT_FALSE(ReadRunValue().has_value());
  EXPECT_TRUE(launch.SetEnabled(false)) << "turning off what is already off succeeds";
}

TEST_F(LaunchAtLoginWinTest, EntryTurnedOffInTaskManagerReadsAsOff)
{
  auto launch = Make();
  ASSERT_TRUE(launch.SetEnabled(true));

  WriteApprovedFlag(0x03);
  EXPECT_FALSE(launch.IsEnabled());

  WriteApprovedFlag(0x02);
  EXPECT_TRUE(launch.IsEnabled());
}

TEST_F(LaunchAtLoginWinTest, TurningOnClearsTheTaskManagerMark)
{
  auto launch = Make();
  ASSERT_TRUE(launch.SetEnabled(true));
  WriteApprovedFlag(0x03);
  ASSERT_FALSE(launch.IsEnabled());

  ASSERT_TRUE(launch.SetEnabled(true));

  EXPECT_TRUE(launch.IsEnabled());
  EXPECT_FALSE(HasApprovedValue());
}

}  // namespace
}  // namespace blinkbreak

#endif  // _WIN32
