// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_url_opener.cpp
/// @brief Unit tests for the links the URL opener accepts. No test opens a real browser.

#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{
namespace
{

/// @test The About tab's links are accepted, whatever the case of the scheme.
TEST(UrlOpenerTest, WebAndMailLinksAreOpenable)
{
  EXPECT_TRUE(IsOpenableUrl("https://github.com/nurgalive/blinkbreak"));
  EXPECT_TRUE(IsOpenableUrl("http://example.com"));
  EXPECT_TRUE(IsOpenableUrl("mailto:blinkbreak@nurgalive.com"));
  EXPECT_TRUE(IsOpenableUrl("HTTPS://example.com"));
}

/// @test Paths and other schemes could start a program or open a file, so they are refused.
TEST(UrlOpenerTest, FilesAndOtherSchemesAreNotOpenable)
{
  EXPECT_FALSE(IsOpenableUrl(R"(C:\Windows\System32\cmd.exe)"));
  EXPECT_FALSE(IsOpenableUrl("file:///C:/Windows/System32/cmd.exe"));
  EXPECT_FALSE(IsOpenableUrl("ms-settings:startupapps"));
  EXPECT_FALSE(IsOpenableUrl("javascript:alert(1)"));
  EXPECT_FALSE(IsOpenableUrl(""));
}

/// @test A scheme with nothing after it, or a link with a space or control character, is refused.
TEST(UrlOpenerTest, IncompleteOrBrokenLinksAreNotOpenable)
{
  EXPECT_FALSE(IsOpenableUrl("https://"));
  EXPECT_FALSE(IsOpenableUrl("mailto:"));
  EXPECT_FALSE(IsOpenableUrl("https://example.com/a b"));
  EXPECT_FALSE(IsOpenableUrl("https://example.com/\n"));
}

}  // namespace
}  // namespace blinkbreak::platform
