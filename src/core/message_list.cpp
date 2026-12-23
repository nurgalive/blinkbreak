// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file message_list.cpp
/// @brief Implementation of the changes to the messages of a break type.

#include "message_list.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace blinkbreak
{

namespace
{

std::string_view Trim(std::string_view text)
{
  constexpr std::string_view kSpaces = " \t\r\n";
  const auto first = text.find_first_not_of(kSpaces);
  if (first == std::string_view::npos)
  {
    return {};
  }
  return text.substr(first, text.find_last_not_of(kSpaces) - first + 1);
}

/// Whether UTF-8 text has too many characters: every byte counts but the continuation bytes.
bool IsTooLong(std::string_view text)
{
  const auto characters = std::ranges::count_if(
      text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; });
  return std::cmp_greater(characters, kMaxMessageLength);
}

std::unexpected<std::string> TooLongError()
{
  return std::unexpected(std::format("A message can have up to {} characters.", kMaxMessageLength));
}

}  // namespace

std::expected<MessageList, std::string> AddMessage(const MessageList& messages,
                                                   std::string_view text)
{
  const std::string_view message = Trim(text);
  if (IsTooLong(message))
  {
    return TooLongError();
  }
  MessageList changed = messages;
  if (!message.empty())
  {
    changed.emplace_back(message);
  }
  return changed;
}

std::expected<MessageList, std::string> EditMessage(const MessageList& messages, std::size_t index,
                                                    std::string_view text)
{
  // A message written by hand in config.json can be longer or have spaces around it. Moving the
  // focus through its field must not change it.
  if (index >= messages.size() || messages[index] == text)
  {
    return messages;
  }
  const std::string_view message = Trim(text);
  if (message.empty())
  {
    return RemoveMessage(messages, index);
  }
  if (IsTooLong(message))
  {
    return TooLongError();
  }
  MessageList changed = messages;
  changed[index] = message;
  return changed;
}

std::expected<MessageList, std::string> RemoveMessage(const MessageList& messages,
                                                      std::size_t index)
{
  if (index >= messages.size())
  {
    return messages;
  }
  if (messages.size() == 1)
  {
    return std::unexpected("Keep at least one message.");
  }
  MessageList changed = messages;
  changed.erase(changed.begin() + static_cast<std::ptrdiff_t>(index));
  return changed;
}

}  // namespace blinkbreak
