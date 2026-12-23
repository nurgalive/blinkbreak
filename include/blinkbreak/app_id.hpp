// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file app_id.hpp
/// @brief The ids by which Windows names the apps that use the microphone and camera.

#ifndef BLINKBREAK_APP_ID_HPP
#define BLINKBREAK_APP_ID_HPP

#include <algorithm>
#include <string>
#include <string_view>

namespace blinkbreak
{

/// @brief Returns @p text with the letters A to Z in lower case.
[[nodiscard]] inline std::string ToLowerCase(std::string_view text)
{
  std::string lower(text);
  std::ranges::transform(lower, lower.begin(), [](char c)
                         { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
  return lower;
}

/// @brief Whether two ids name the same app. Upper and lower case make no difference.
[[nodiscard]] inline bool IsSameApp(std::string_view a, std::string_view b)
{
  return ToLowerCase(a) == ToLowerCase(b);
}

/// @brief The part of an app's id that means something to people.
/// @details The id of an app from the Store is its name, an underscore and the 13 letters and
/// digits of its publisher, which are left out. The id of a desktop app is its file name.
[[nodiscard]] inline std::string AppLabel(std::string_view id)
{
  constexpr std::size_t kPublisherLength = 13;
  const auto is_letter_or_digit = [](char c)
  { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); };

  const std::size_t separator = id.rfind('_');
  if (separator != std::string_view::npos && separator > 0)
  {
    const std::string_view publisher = id.substr(separator + 1);
    if (publisher.size() == kPublisherLength && std::ranges::all_of(publisher, is_letter_or_digit))
    {
      id = id.substr(0, separator);
    }
  }
  return std::string(id);
}

}  // namespace blinkbreak

#endif  // BLINKBREAK_APP_ID_HPP
