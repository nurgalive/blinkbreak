// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file url_opener_win.cpp
/// @brief Opens links with the program Windows has for them, through ShellExecuteW.

#include "url_opener_win.hpp"

// clang-format off: shellapi.h needs the types windows.h declares.
#ifndef NOMINMAX
  #define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
// clang-format on

#include <cstdint>
#include <memory>

#include <spdlog/spdlog.h>

namespace blinkbreak::platform
{
namespace
{

std::wstring Utf8ToWide(const std::string& text)
{
  if (text.empty())
  {
    return {};
  }
  const int size =
      MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  if (size <= 0)
  {
    return {};
  }
  std::wstring wide(static_cast<size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
  return wide;
}

}  // namespace

bool UrlOpenerWin::Open(const std::string& url)
{
  if (!IsOpenableUrl(url))
  {
    spdlog::warn("Not opening '{}': only http, https and mailto links are opened", url);
    return false;
  }

  const std::wstring wide = Utf8ToWide(url);
  // ShellExecuteW returns a value above 32 on success.
  const auto result = reinterpret_cast<std::intptr_t>(
      ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
  if (result <= 32)
  {
    spdlog::warn("Could not open '{}': ShellExecuteW returned {}", url, result);
    return false;
  }

  spdlog::info("Opened '{}'", url);
  return true;
}

std::unique_ptr<IUrlOpener> CreateUrlOpener()
{
  return std::make_unique<UrlOpenerWin>();
}

}  // namespace blinkbreak::platform
