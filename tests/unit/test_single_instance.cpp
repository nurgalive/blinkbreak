// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_single_instance.cpp
/// @brief Unit tests for the Windows single-instance guard.

#include <chrono>
#include <string>

#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"

#ifdef _WIN32
  #include "platform/windows/single_instance_win.hpp"
#endif

namespace blinkbreak::platform
{
namespace
{

#ifdef _WIN32

/// A lock name unique to this process and test, so parallel ctest runs do not collide.
std::string UniqueName()
{
  const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
  return "BlinkBreak.Test." + std::to_string(GetCurrentProcessId()) + "." + info->name();
}

/// Dispatches this thread's messages until `done` returns true or the timeout passes.
template <typename Predicate>
bool PumpMessagesUntil(Predicate done, std::chrono::milliseconds timeout)
{
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (!done() && std::chrono::steady_clock::now() < deadline)
  {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE) != 0)
    {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (!done())
    {
      MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
    }
  }
  return done();
}

TEST(SingleInstanceTest, FirstInstanceIsPrimary)
{
  auto first = CreateSingleInstance(UniqueName());
  ASSERT_NE(first, nullptr);
  EXPECT_TRUE(first->IsPrimary());
}

TEST(SingleInstanceTest, SecondInstanceWithTheSameNameIsNotPrimary)
{
  const auto name = UniqueName();
  auto first = CreateSingleInstance(name);
  auto second = CreateSingleInstance(name);
  EXPECT_TRUE(first->IsPrimary());
  EXPECT_FALSE(second->IsPrimary());
}

TEST(SingleInstanceTest, DifferentNamesDoNotBlockEachOther)
{
  auto first = CreateSingleInstance(UniqueName() + ".A");
  auto second = CreateSingleInstance(UniqueName() + ".B");
  EXPECT_TRUE(first->IsPrimary());
  EXPECT_TRUE(second->IsPrimary());
}

TEST(SingleInstanceTest, LockIsReleasedWhenThePrimaryIsDestroyed)
{
  const auto name = UniqueName();
  {
    auto first = CreateSingleInstance(name);
    ASSERT_TRUE(first->IsPrimary());
  }
  auto next = CreateSingleInstance(name);
  EXPECT_TRUE(next->IsPrimary());
}

TEST(SingleInstanceTest, SecondaryDoesNotKeepTheLockAlive)
{
  const auto name = UniqueName();
  auto first = CreateSingleInstance(name);
  auto second = CreateSingleInstance(name);
  ASSERT_FALSE(second->IsPrimary());
  first.reset();
  // `second` closed its handle in the constructor, so the name is free again.
  auto third = CreateSingleInstance(name);
  EXPECT_TRUE(third->IsPrimary());
}

TEST(SingleInstanceTest, PrimaryCreatesAMessageOnlyActivationWindow)
{
  SingleInstanceWin primary(UniqueName());
  ASSERT_TRUE(primary.IsPrimary());
  ASSERT_NE(primary.GetWindowHandle(), nullptr);
  // A top-level window's parent is the desktop; a message-only window's is not.
  EXPECT_NE(GetAncestor(primary.GetWindowHandle(), GA_PARENT), GetDesktopWindow());
  EXPECT_FALSE(IsWindowVisible(primary.GetWindowHandle()));
}

TEST(SingleInstanceTest, ActivatePrimaryRunsThePrimaryCallbackOnItsThread)
{
  const auto name = UniqueName();
  auto primary = CreateSingleInstance(name);
  int activations = 0;
  primary->SetOnActivate([&activations] { ++activations; });

  auto secondary = CreateSingleInstance(name);
  ASSERT_FALSE(secondary->IsPrimary());
  EXPECT_TRUE(secondary->ActivatePrimary());

  // The request is posted, so nothing runs until the primary's thread dispatches messages.
  EXPECT_EQ(activations, 0);
  EXPECT_TRUE(
      PumpMessagesUntil([&activations] { return activations > 0; }, std::chrono::seconds(2)));
  EXPECT_EQ(activations, 1);
}

TEST(SingleInstanceTest, ActivatePrimaryFromThePrimaryDoesNothing)
{
  auto primary = CreateSingleInstance(UniqueName());
  int activations = 0;
  primary->SetOnActivate([&activations] { ++activations; });
  EXPECT_FALSE(primary->ActivatePrimary());
  PumpMessagesUntil([] { return false; }, std::chrono::milliseconds(50));
  EXPECT_EQ(activations, 0);
}

TEST(SingleInstanceTest, ActivationWithoutACallbackIsHarmless)
{
  const auto name = UniqueName();
  auto primary = CreateSingleInstance(name);
  auto secondary = CreateSingleInstance(name);
  EXPECT_TRUE(secondary->ActivatePrimary());
  PumpMessagesUntil([] { return false; }, std::chrono::milliseconds(50));
}

#endif  // _WIN32

}  // namespace
}  // namespace blinkbreak::platform
