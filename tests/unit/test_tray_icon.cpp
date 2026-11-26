/// @file test_tray_icon.cpp
/// @brief Unit tests for the no-op tray icon backend (BLINKBREAK_DISABLE_TRAY).

#include <cstdint>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{
namespace
{

TEST(NullTrayIconTest, CreateReturnsInstance)
{
  auto tray = CreateNullTrayIcon();
  ASSERT_NE(tray, nullptr);
}

TEST(NullTrayIconTest, CreateReturnsIndependentInstances)
{
  auto first = CreateNullTrayIcon();
  auto second = CreateNullTrayIcon();
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_NE(first.get(), second.get());
}

// The Windows backend refuses to show the icon until a host window is set;
// the null backend has no such requirement.
TEST(NullTrayIconTest, ShowSucceedsWithoutHostWindow)
{
  auto tray = CreateNullTrayIcon();
  EXPECT_TRUE(tray->Show());
  EXPECT_TRUE(tray->Show());
}

TEST(NullTrayIconTest, ShowHideCycleSucceeds)
{
  auto tray = CreateNullTrayIcon();
  for (int i = 0; i < 3; ++i)
  {
    EXPECT_TRUE(tray->Show());
    tray->Hide();
  }
}

TEST(NullTrayIconTest, SettersAcceptAnyInputWithoutInvokingCallbacks)
{
  auto tray = CreateNullTrayIcon();
  int calls = 0;

  tray->SetOnClick([&calls]() { ++calls; });
  tray->SetOnDoubleClick([&calls]() { ++calls; });
  tray->SetTooltip("");
  tray->SetTooltip(std::string(1024, 'x'));
  tray->SetMenu({});
  tray->SetMenu({{.text = "Item", .callback = [&calls]() { ++calls; }},
                 {.is_separator = true},
                 {.text = "Disabled", .enabled = false, .checked = true}});
  tray->SetIcon(0);
  tray->SetIcon(1);
  tray->SetIcon(-1);
  tray->SetHostWindow(0);
  tray->SetHostWindow(static_cast<std::uintptr_t>(0x1234));
  tray->Hide();

  EXPECT_EQ(calls, 0);
}

TEST(NullTrayIconTest, NullCallbacksAreAccepted)
{
  auto tray = CreateNullTrayIcon();
  tray->SetOnClick(nullptr);
  tray->SetOnDoubleClick(nullptr);
  EXPECT_TRUE(tray->Show());
}

}  // namespace
}  // namespace blinkbreak::platform
