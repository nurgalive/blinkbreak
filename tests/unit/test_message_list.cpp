// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_message_list.cpp
/// @brief Unit tests for the changes to the messages of a break type.

#include <string>

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "core/message_list.hpp"

namespace blinkbreak
{
namespace
{

using ::testing::ElementsAre;

const MessageList kMessages = {"First", "Second", "Third"};

TEST(MessageListTest, AddsAMessageAtTheEndWithoutOuterSpaces)
{
  EXPECT_THAT(AddMessage(kMessages, "  Drink some water\t"),
              ::testing::Optional(ElementsAre("First", "Second", "Third", "Drink some water")));
}

TEST(MessageListTest, AddingNothingChangesNothing)
{
  EXPECT_EQ(AddMessage(kMessages, ""), kMessages);
  EXPECT_EQ(AddMessage(kMessages, " \n "), kMessages);
}

TEST(MessageListTest, EditsOneMessage)
{
  EXPECT_THAT(EditMessage(kMessages, 1, " Look up "),
              ::testing::Optional(ElementsAre("First", "Look up", "Third")));
}

TEST(MessageListTest, EditingAMessageToNothingRemovesIt)
{
  EXPECT_THAT(EditMessage(kMessages, 0, "  "), ::testing::Optional(ElementsAre("Second", "Third")));
}

TEST(MessageListTest, RemovesOneMessage)
{
  EXPECT_THAT(RemoveMessage(kMessages, 1), ::testing::Optional(ElementsAre("First", "Third")));
}

TEST(MessageListTest, TheLastMessageStays)
{
  const MessageList one = {"Only"};

  EXPECT_FALSE(RemoveMessage(one, 0).has_value());
  EXPECT_FALSE(EditMessage(one, 0, "").has_value());
}

TEST(MessageListTest, AnIndexBehindTheEndChangesNothing)
{
  EXPECT_EQ(EditMessage(kMessages, 3, "Fourth"), kMessages);
  EXPECT_EQ(RemoveMessage(kMessages, 3), kMessages);
}

TEST(MessageListTest, AMessageCanHaveTwoHundredCharacters)
{
  // Two bytes each, so the limit counts characters.
  std::string longest;
  for (std::size_t i = 0; i < kMaxMessageLength; ++i)
  {
    longest += "\xC3\xA4";
  }

  EXPECT_TRUE(AddMessage(kMessages, longest).has_value());
  EXPECT_TRUE(EditMessage(kMessages, 0, longest).has_value());
  EXPECT_FALSE(AddMessage(kMessages, longest + "!").has_value());
  EXPECT_FALSE(EditMessage(kMessages, 0, longest + "!").has_value());
}

// Written by hand in config.json, and then only visited with the Tab key.
TEST(MessageListTest, AMessageThatWasNotEditedStaysAsItIs)
{
  const MessageList by_hand = {" Two\nlines ", std::string(300, 'x')};

  EXPECT_EQ(EditMessage(by_hand, 0, by_hand[0]), by_hand);
  EXPECT_EQ(EditMessage(by_hand, 1, by_hand[1]), by_hand);
}

}  // namespace
}  // namespace blinkbreak
