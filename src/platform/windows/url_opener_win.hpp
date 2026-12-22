// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file url_opener_win.hpp
/// @brief Opens links with the program Windows has for them, through ShellExecuteW.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_URL_OPENER_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_URL_OPENER_WIN_HPP

#include <string>

#include "../platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief Opens http, https and mailto links in the default browser or mail app.
/// @details Call on a thread that has initialized COM; the UI thread has.
class UrlOpenerWin : public IUrlOpener
{
public:
  bool Open(const std::string& url) override;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_WINDOWS_URL_OPENER_WIN_HPP
