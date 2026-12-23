// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_tray_icon.cpp
/// @brief Unit tests for the no-op tray icon backend (BLINKBREAK_DISABLE_TRAY) and the Windows
/// tray window.

#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"

#ifdef _WIN32
  #include "platform/windows/tray_icon_win.hpp"
#endif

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

TEST(NullTrayIconTest, ShowSucceedsRepeatedly)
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

#ifdef _WIN32

/// Records Shell_NotifyIconW calls instead of touching the real notification area.
struct FakeShell
{
  struct Call
  {
    DWORD message;
    HWND window;
    GUID guid;
    UINT flags;
    std::wstring tip;
  };

  std::vector<Call> calls;
  bool fail_add = false;

  TrayIconWin::ShellNotifyFunction Function()
  {
    return [this](DWORD message, NOTIFYICONDATAW* data) -> BOOL
    {
      calls.push_back({message, data->hWnd, data->guidItem, data->uFlags, data->szTip});
      return message == NIM_ADD && fail_add ? FALSE : TRUE;
    };
  }

  [[nodiscard]] std::vector<DWORD> Messages() const
  {
    std::vector<DWORD> messages;
    for (const auto& call : calls)
    {
      messages.push_back(call.message);
    }
    return messages;
  }
};

void SendTaskbarCreated(HWND window)
{
  SendMessageW(window, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
}

// The tray must not depend on the Slint main window, which Slint can destroy and recreate. It
// needs a top-level window: a message-only (HWND_MESSAGE) one does not get the TaskbarCreated
// broadcast.
TEST(TrayIconWinTest, OwnsHiddenTopLevelWindow)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());

  const HWND window = tray.WindowHandle();
  ASSERT_NE(window, nullptr);
  EXPECT_TRUE(IsWindow(window));
  EXPECT_FALSE(IsWindowVisible(window));
  EXPECT_EQ(GetAncestor(window, GA_PARENT), GetDesktopWindow());
  EXPECT_EQ(GetWindowThreadProcessId(window, nullptr), GetCurrentThreadId());
}

TEST(TrayIconWinTest, ShowAddsIconForOwnWindow)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());

  EXPECT_TRUE(tray.Show());
  ASSERT_EQ(shell.Messages(), (std::vector<DWORD>{NIM_ADD, NIM_SETVERSION}));
  EXPECT_EQ(shell.calls[0].window, tray.WindowHandle());

  EXPECT_TRUE(tray.Show());
  EXPECT_EQ(shell.calls.size(), 2U);
}

TEST(TrayIconWinTest, TaskbarCreatedAddsVisibleIconAgain)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());
  ASSERT_TRUE(tray.Show());
  shell.calls.clear();

  SendTaskbarCreated(tray.WindowHandle());
  SendTaskbarCreated(tray.WindowHandle());

  EXPECT_EQ(shell.Messages(),
            (std::vector<DWORD>{NIM_ADD, NIM_SETVERSION, NIM_ADD, NIM_SETVERSION}));
}

TEST(TrayIconWinTest, TaskbarCreatedLeavesHiddenIconAlone)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());

  SendTaskbarCreated(tray.WindowHandle());
  EXPECT_TRUE(shell.calls.empty());

  ASSERT_TRUE(tray.Show());
  tray.Hide();
  shell.calls.clear();
  SendTaskbarCreated(tray.WindowHandle());
  EXPECT_TRUE(shell.calls.empty());
}

// If the shell still has the icon, NIM_ADD fails; the tray then updates the existing icon.
TEST(TrayIconWinTest, TaskbarCreatedModifiesIconTheShellStillHas)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());
  ASSERT_TRUE(tray.Show());
  shell.calls.clear();
  shell.fail_add = true;

  SendTaskbarCreated(tray.WindowHandle());

  EXPECT_EQ(shell.Messages(), (std::vector<DWORD>{NIM_ADD, NIM_MODIFY, NIM_SETVERSION}));
}

// The tray uses NOTIFYICON_VERSION_4, which hides the tooltip unless NIF_SHOWTIP asks for it.
TEST(TrayIconWinTest, EveryUpdateAsksForTheTooltip)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());
  ASSERT_TRUE(tray.Show());
  tray.SetTooltip("BlinkBreak - Paused");
  tray.SetIcon(1);
  tray.SetIcon(0);
  shell.fail_add = true;
  SendTaskbarCreated(tray.WindowHandle());

  int updates = 0;
  for (const auto& call : shell.calls)
  {
    if (call.message == NIM_ADD || call.message == NIM_MODIFY)
    {
      ++updates;
      EXPECT_NE(call.flags & NIF_SHOWTIP, 0U) << "message " << call.message;
    }
  }
  EXPECT_EQ(updates, 6) << "add, tooltip, two icons, and the add and update after TaskbarCreated";
}

// AppController refreshes the tray status every 100 ms, but the text changes at most once a second.
TEST(TrayIconWinTest, SetTooltipUpdatesTheShellOnlyWhenTheTextChanges)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());
  ASSERT_TRUE(tray.Show());
  shell.calls.clear();

  tray.SetTooltip("BlinkBreak - Short break in 19:59");
  tray.SetTooltip("BlinkBreak - Short break in 19:59");
  tray.SetTooltip("BlinkBreak - Short break in 19:59");
  tray.SetTooltip("BlinkBreak - Short break in 19:58");

  ASSERT_EQ(shell.Messages(), (std::vector<DWORD>{NIM_MODIFY, NIM_MODIFY}));
  EXPECT_EQ(shell.calls[0].flags, static_cast<UINT>(NIF_TIP | NIF_SHOWTIP | NIF_GUID));
  EXPECT_EQ(shell.calls[0].tip, L"BlinkBreak - Short break in 19:59");
  EXPECT_EQ(shell.calls[1].tip, L"BlinkBreak - Short break in 19:58");
}

// A tooltip set while the icon is hidden is shown with the icon, and setting it again is a no-op.
TEST(TrayIconWinTest, SetTooltipWhileHiddenIsUsedWhenShown)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());

  tray.SetTooltip("BlinkBreak - Paused");
  EXPECT_TRUE(shell.calls.empty());

  ASSERT_TRUE(tray.Show());
  ASSERT_FALSE(shell.calls.empty());
  EXPECT_EQ(shell.calls[0].message, static_cast<DWORD>(NIM_ADD));
  EXPECT_EQ(shell.calls[0].tip, L"BlinkBreak - Paused");

  shell.calls.clear();
  tray.SetTooltip("BlinkBreak - Paused");
  EXPECT_TRUE(shell.calls.empty());
}

TEST(TrayIconWinTest, TrayMessagesRunClickCallbacks)
{
  FakeShell shell;
  TrayIconWin tray(shell.Function());
  int clicks = 0;
  int double_clicks = 0;
  tray.SetOnClick([&clicks]() { ++clicks; });
  tray.SetOnDoubleClick([&double_clicks]() { ++double_clicks; });

  SendMessageW(tray.WindowHandle(), TrayIconWin::kCallbackMessage, 0, MAKELPARAM(WM_LBUTTONUP, 1));
  SendMessageW(tray.WindowHandle(), TrayIconWin::kCallbackMessage, 0,
               MAKELPARAM(WM_LBUTTONDBLCLK, 1));

  EXPECT_EQ(clicks, 1);
  EXPECT_EQ(double_clicks, 1);
}

TEST(TrayIconWinTest, DestructorRemovesIconAndWindow)
{
  FakeShell shell;
  HWND window = nullptr;
  {
    TrayIconWin tray(shell.Function());
    window = tray.WindowHandle();
    ASSERT_TRUE(tray.Show());
  }

  ASSERT_FALSE(shell.calls.empty());
  EXPECT_EQ(shell.calls.back().message, static_cast<DWORD>(NIM_DELETE));
  EXPECT_FALSE(IsWindow(window));
}

// Two trays (as in these tests) share the window class; destroying one must not break the other.
TEST(TrayIconWinTest, SecondInstanceKeepsWorkingAfterFirstIsDestroyed)
{
  FakeShell shell;
  auto first = std::make_unique<TrayIconWin>(shell.Function());
  TrayIconWin second(shell.Function());
  first.reset();

  ASSERT_NE(second.WindowHandle(), nullptr);
  int clicks = 0;
  second.SetOnClick([&clicks]() { ++clicks; });
  SendMessageW(second.WindowHandle(), TrayIconWin::kCallbackMessage, 0,
               MAKELPARAM(WM_LBUTTONUP, 1));
  EXPECT_EQ(clicks, 1);

  TrayIconWin third(shell.Function());
  EXPECT_NE(third.WindowHandle(), nullptr);
}

#endif  // _WIN32

}  // namespace
}  // namespace blinkbreak::platform
