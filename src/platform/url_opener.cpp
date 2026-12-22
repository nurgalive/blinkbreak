// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file url_opener.cpp
/// @brief The check for which links IUrlOpener opens.

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>

#include "platform_interface.hpp"

namespace blinkbreak::platform
{

bool IsOpenableUrl(std::string_view url)
{
  // A space or control character has no place in a link and could end one early.
  if (std::ranges::any_of(url, [](char c) { return static_cast<unsigned char>(c) <= ' '; }))
  {
    return false;
  }

  constexpr std::array<std::string_view, 3> kSchemes{"http://", "https://", "mailto:"};
  return std::ranges::any_of(kSchemes,
                             [url](std::string_view scheme)
                             {
                               return url.size() > scheme.size() &&
                                      std::ranges::equal(
                                          url.substr(0, scheme.size()), scheme,
                                          [](char a, char b)
                                          {
                                            return std::tolower(static_cast<unsigned char>(a)) ==
                                                   static_cast<unsigned char>(b);
                                          });
                             });
}

}  // namespace blinkbreak::platform
