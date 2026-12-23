// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file message_list.hpp
/// @brief The changes the settings tab makes to the messages of a break type.

#ifndef BLINKBREAK_CORE_MESSAGE_LIST_HPP
#define BLINKBREAK_CORE_MESSAGE_LIST_HPP

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace blinkbreak
{

/// @brief The messages of a break type, in the order in which they are shown.
using MessageList = std::vector<std::string>;

/// @brief The most characters a message can have, so that it cannot push the buttons off the
/// break screen.
inline constexpr std::size_t kMaxMessageLength = 200;

/// @brief Adds a message at the end.
/// @details Spaces around @p text are dropped. A text without anything else changes nothing.
/// @return The new list, or a message for the user if @p text is too long.
[[nodiscard]] std::expected<MessageList, std::string> AddMessage(const MessageList& messages,
                                                                 std::string_view text);

/// @brief Replaces the message at @p index.
/// @details Spaces around @p text are dropped, unless it is the message as it was. A text without
/// anything else removes the message. An @p index behind the end changes nothing.
/// @return The new list, or a message for the user if @p text is too long or the list would be
/// empty.
[[nodiscard]] std::expected<MessageList, std::string> EditMessage(const MessageList& messages,
                                                                  std::size_t index,
                                                                  std::string_view text);

/// @brief Removes the message at @p index. An @p index behind the end changes nothing.
/// @return The new list, or a message for the user if it would be empty.
[[nodiscard]] std::expected<MessageList, std::string> RemoveMessage(const MessageList& messages,
                                                                    std::size_t index);

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_MESSAGE_LIST_HPP
