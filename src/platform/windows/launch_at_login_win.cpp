// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file launch_at_login_win.cpp
/// @brief Starting at sign-in through the HKEY_CURRENT_USER Run key.

#include "launch_at_login_win.hpp"

#ifndef NOMINMAX
  #define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <memory>
#include <type_traits>
#include <utility>

#include <blinkbreak/path_text.hpp>
#include <spdlog/spdlog.h>

namespace blinkbreak::platform
{
namespace
{

std::filesystem::path RunningExecutable()
{
  std::wstring buffer(MAX_PATH, L'\0');
  while (true)
  {
    const DWORD length =
        GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0)
    {
      return {};
    }
    if (length < buffer.size())
    {
      buffer.resize(length);
      return buffer;
    }
    buffer.resize(buffer.size() * 2);
  }
}

/// Whether Task Manager or Settings turned the entry off: the first byte of its StartupApproved
/// value is odd.
bool IsTurnedOffByTheUser(const LaunchAtLoginKeys& keys)
{
  std::array<BYTE, 64> data{};
  auto size = static_cast<DWORD>(data.size());
  const LSTATUS status =
      RegGetValueW(HKEY_CURRENT_USER, keys.approved.c_str(), keys.value_name.c_str(),
                   RRF_RT_REG_BINARY, nullptr, data.data(), &size);
  return status == ERROR_SUCCESS && size > 0 && (data[0] & 1U) != 0;
}

/// Deletes a value; one that does not exist counts as deleted.
LSTATUS DeleteValue(const std::wstring& key, const std::wstring& name)
{
  const LSTATUS status = RegDeleteKeyValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str());
  return status == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : status;
}

struct KeyCloser
{
  void operator()(HKEY key) const { RegCloseKey(key); }
};
using UniqueKey = std::unique_ptr<std::remove_pointer_t<HKEY>, KeyCloser>;

}  // namespace

LaunchAtLoginWin::LaunchAtLoginWin(LaunchAtLoginKeys keys, std::filesystem::path executable)
    : keys_(std::move(keys)),
      executable_(executable.empty() ? RunningExecutable() : std::move(executable))
{
}

bool LaunchAtLoginWin::IsEnabled() const
{
  const LSTATUS status =
      RegGetValueW(HKEY_CURRENT_USER, keys_.run.c_str(), keys_.value_name.c_str(),
                   RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, nullptr, nullptr);
  return status == ERROR_SUCCESS && !IsTurnedOffByTheUser(keys_);
}

bool LaunchAtLoginWin::SetEnabled(bool enabled)
{
  if (!enabled)
  {
    const LSTATUS status = DeleteValue(keys_.run, keys_.value_name);
    static_cast<void>(DeleteValue(keys_.approved, keys_.value_name));
    if (status != ERROR_SUCCESS)
    {
      spdlog::error("Start with Windows: cannot remove the Run entry (error {})", status);
      return false;
    }
    spdlog::info("Start with Windows turned off");
    return true;
  }

  if (executable_.empty())
  {
    spdlog::error("Start with Windows: the path of the running program is unknown");
    return false;
  }

  HKEY raw_key = nullptr;
  LSTATUS status =
      RegCreateKeyExW(HKEY_CURRENT_USER, keys_.run.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                      KEY_SET_VALUE, nullptr, &raw_key, nullptr);
  if (status != ERROR_SUCCESS)
  {
    spdlog::error("Start with Windows: cannot open the Run key (error {})", status);
    return false;
  }
  const UniqueKey key(raw_key);

  // Quoted, because the path can contain spaces.
  const std::wstring command = L"\"" + executable_.native() + L"\"";
  status = RegSetValueExW(key.get(), keys_.value_name.c_str(), 0, REG_SZ,
                          reinterpret_cast<const BYTE*>(command.c_str()),
                          static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
  if (status != ERROR_SUCCESS)
  {
    spdlog::error("Start with Windows: cannot write the Run entry (error {})", status);
    return false;
  }

  // An entry turned off in Task Manager stays off until this mark is gone.
  status = DeleteValue(keys_.approved, keys_.value_name);
  if (status != ERROR_SUCCESS)
  {
    spdlog::error("Start with Windows: cannot clear the StartupApproved mark (error {})", status);
    return IsEnabled();
  }
  spdlog::info("Start with Windows turned on for {}", PathToUtf8(executable_));
  return true;
}

std::unique_ptr<ILaunchAtLogin> CreateLaunchAtLogin()
{
  return std::make_unique<LaunchAtLoginWin>();
}

}  // namespace blinkbreak::platform
