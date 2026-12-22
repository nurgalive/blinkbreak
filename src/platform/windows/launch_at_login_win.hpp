// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file launch_at_login_win.hpp
/// @brief Starts BlinkBreak when the user signs in to Windows, through the registry's Run key.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_LAUNCH_AT_LOGIN_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_LAUNCH_AT_LOGIN_WIN_HPP

#include <filesystem>
#include <string>

#include "../platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief The registry keys LaunchAtLoginWin uses, all under HKEY_CURRENT_USER.
struct LaunchAtLoginKeys
{
  /// The key whose values Windows runs at sign-in.
  std::wstring run = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
  /// Where Task Manager and Settings record that the user turned an entry off.
  std::wstring approved =
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
  /// The value name in both keys.
  std::wstring value_name = L"BlinkBreak";
};

/// @brief Windows implementation of ILaunchAtLogin.
///
/// The registry is the only record of the setting; it is not in config.json. Turning the entry
/// off on Task Manager's Startup apps page or in Settings keeps the Run value and writes a binary
/// value to the StartupApproved key whose first byte is odd (2 is on, 3 is off), so IsEnabled()
/// reads both. Turning it on writes the running executable's path to the Run key and removes
/// that mark.
class LaunchAtLoginWin : public ILaunchAtLogin
{
public:
  /// @param keys The registry keys; tests pass keys of their own.
  /// @param executable The program to start; empty means the running executable.
  explicit LaunchAtLoginWin(LaunchAtLoginKeys keys = {}, std::filesystem::path executable = {});

  [[nodiscard]] bool IsEnabled() const override;
  bool SetEnabled(bool enabled) override;

private:
  LaunchAtLoginKeys keys_;
  std::filesystem::path executable_;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_LAUNCH_AT_LOGIN_WIN_HPP
