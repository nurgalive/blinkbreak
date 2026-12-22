// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file test_notification.cpp
/// @brief Unit tests for notification manager interfaces.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include "platform/platform_interface.hpp"
#include "system_tests.hpp"

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <objbase.h>
  #include <shlobj.h>
  #include <windows.h>
  #include <wrl/client.h>

  #include "platform/windows/notification_win.hpp"
#endif

namespace blinkbreak
{
namespace
{

class MockNotificationManager : public platform::INotificationManager
{
public:
  bool Initialize() override
  {
    initialized_ = true;
    return true;
  }

  int64_t Show(const std::string& title, const std::string& message,
               const platform::ToastActions& actions) override
  {
    (void)title;
    (void)message;
    (void)actions;
    if (!initialized_)
    {
      return -1;
    }
    return next_id_++;
  }

  void Hide(int64_t toast_id) override { (void)toast_id; }

  void SetOnAction(std::function<void(platform::NotificationAction)> callback) override
  {
    on_action_ = std::move(callback);
  }

  [[nodiscard]] bool IsSupported() const override { return supported_; }

  void TriggerAction(platform::NotificationAction action)
  {
    if (on_action_)
    {
      on_action_(action);
    }
  }

  void SetSupported(bool value) { supported_ = value; }
  [[nodiscard]] bool IsInitialized() const { return initialized_; }

private:
  bool supported_ = true;
  bool initialized_ = false;
  int64_t next_id_ = 0;
  std::function<void(platform::NotificationAction)> on_action_;
};

// ============================================================================
// Mock Notification Manager Tests
// ============================================================================

TEST(NotificationManagerTest, MockNotificationManagerInitialState)
{
  MockNotificationManager manager;
  EXPECT_TRUE(manager.IsSupported());
  EXPECT_FALSE(manager.IsInitialized());
  EXPECT_TRUE(manager.Initialize());
  EXPECT_TRUE(manager.IsInitialized());
}

TEST(NotificationManagerTest, MockNotificationManagerShowReturnsId)
{
  MockNotificationManager manager;
  manager.Initialize();

  const int64_t id = manager.Show("Title", "Body", {});
  EXPECT_GE(id, 0);
}

TEST(NotificationManagerTest, MockNotificationManagerHideDoesNotThrow)
{
  MockNotificationManager manager;
  manager.Initialize();

  EXPECT_NO_THROW(manager.Hide(1));
  EXPECT_NO_THROW(manager.Hide(-1));
}

TEST(NotificationManagerTest, MockNotificationManagerActionCallback)
{
  MockNotificationManager manager;
  std::vector<platform::NotificationAction> actions;

  manager.SetOnAction([&actions](platform::NotificationAction action)
                      { actions.push_back(action); });

  manager.TriggerAction(platform::NotificationAction::Clicked);
  manager.TriggerAction(platform::NotificationAction::Dismissed);
  manager.TriggerAction(platform::NotificationAction::SkipBreak);
  manager.TriggerAction(platform::NotificationAction::SnoozeBreak);

  ASSERT_EQ(actions.size(), 4u);
  EXPECT_EQ(actions[0], platform::NotificationAction::Clicked);
  EXPECT_EQ(actions[1], platform::NotificationAction::Dismissed);
  EXPECT_EQ(actions[2], platform::NotificationAction::SkipBreak);
  EXPECT_EQ(actions[3], platform::NotificationAction::SnoozeBreak);
}

TEST(NotificationManagerTest, MockNotificationManagerShowWithEmptyStrings)
{
  MockNotificationManager manager;
  manager.Initialize();

  const int64_t id = manager.Show("", "", {});
  EXPECT_GE(id, 0);
}

TEST(NotificationManagerTest, MockNotificationManagerShowAfterInitialize)
{
  MockNotificationManager manager;
  EXPECT_EQ(manager.Show("Title", "Body", {}), -1);

  manager.Initialize();
  EXPECT_GE(manager.Show("Title", "Body", {}), 0);
}

TEST(NotificationManagerTest, MockNotificationManagerMultipleShowCalls)
{
  MockNotificationManager manager;
  manager.Initialize();

  const int64_t id1 = manager.Show("Title1", "Body1", {});
  const int64_t id2 = manager.Show("Title2", "Body2", {});
  EXPECT_NE(id1, id2);
}

TEST(NotificationManagerTest, MockNotificationManagerSetActionCallbackOverwrite)
{
  MockNotificationManager manager;
  int first_count = 0;
  int second_count = 0;

  manager.SetOnAction([&first_count](platform::NotificationAction) { ++first_count; });
  manager.SetOnAction([&second_count](platform::NotificationAction) { ++second_count; });

  manager.TriggerAction(platform::NotificationAction::Clicked);
  EXPECT_EQ(first_count, 0);
  EXPECT_EQ(second_count, 1);
}

// ============================================================================
// NotificationManagerWin with a fake toast backend
// ============================================================================

#ifdef _WIN32

/// Records the calls NotificationManagerWin makes and the threads it makes them on.
struct FakeToastLog
{
  std::mutex mutex;
  int initialize_calls = 0;
  std::vector<std::string> shown;
  std::vector<platform::ToastActions> shown_actions;
  std::vector<int64_t> hidden;
  std::thread::id backend_thread;
  std::function<void(platform::NotificationAction)> on_action;
};

class FakeToastBackend : public platform::IToastBackend
{
public:
  FakeToastBackend(std::shared_ptr<FakeToastLog> log, bool compatible, bool initialize_result)
      : log_(std::move(log)), compatible_(compatible), initialize_result_(initialize_result)
  {
  }

  [[nodiscard]] bool IsCompatible() const override { return compatible_; }

  bool Initialize() override
  {
    std::lock_guard lock(log_->mutex);
    ++log_->initialize_calls;
    log_->backend_thread = std::this_thread::get_id();
    return initialize_result_;
  }

  int64_t Show(const std::string& title, const std::string& message,
               const platform::ToastActions& actions,
               std::function<void(platform::NotificationAction)> on_action) override
  {
    std::lock_guard lock(log_->mutex);
    log_->shown.push_back(title + "|" + message);
    log_->shown_actions.push_back(actions);
    log_->on_action = std::move(on_action);
    return 40 + static_cast<int64_t>(log_->shown.size());
  }

  void Hide(int64_t toast_id) override
  {
    std::lock_guard lock(log_->mutex);
    log_->hidden.push_back(toast_id);
  }

private:
  std::shared_ptr<FakeToastLog> log_;
  bool compatible_;
  bool initialize_result_;
};

std::unique_ptr<platform::NotificationManagerWin> MakeManager(
    const std::shared_ptr<FakeToastLog>& log, bool compatible = true, bool initialize_result = true)
{
  return std::make_unique<platform::NotificationManagerWin>(
      std::make_unique<FakeToastBackend>(log, compatible, initialize_result));
}

TEST(NotificationManagerWinTest, InitializeRunsOnceOnTheWorkerThread)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log);

  EXPECT_TRUE(manager->Initialize());
  EXPECT_TRUE(manager->Initialize());

  std::lock_guard lock(log->mutex);
  EXPECT_EQ(log->initialize_calls, 1);
  EXPECT_NE(log->backend_thread, std::this_thread::get_id());
}

TEST(NotificationManagerWinTest, IncompatibleSystemIsNotInitialized)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log, /*compatible=*/false);

  EXPECT_FALSE(manager->IsSupported());
  EXPECT_FALSE(manager->Initialize());

  std::lock_guard lock(log->mutex);
  EXPECT_EQ(log->initialize_calls, 0);
}

TEST(NotificationManagerWinTest, FailedInitializeIsTriedAgain)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log, true, /*initialize_result=*/false);

  EXPECT_FALSE(manager->Initialize());
  EXPECT_FALSE(manager->Initialize());
  EXPECT_EQ(manager->Show("Title", "Body", {}), -1);

  std::lock_guard lock(log->mutex);
  EXPECT_EQ(log->initialize_calls, 2);
  EXPECT_TRUE(log->shown.empty());
}

TEST(NotificationManagerWinTest, ShowBeforeInitializeShowsNothing)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log);

  EXPECT_EQ(manager->Show("Title", "Body", {}), -1);

  std::lock_guard lock(log->mutex);
  EXPECT_TRUE(log->shown.empty());
}

TEST(NotificationManagerWinTest, ShowPassesTheTextAndReturnsTheBackendId)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log);
  ASSERT_TRUE(manager->Initialize());

  EXPECT_EQ(manager->Show("Short break in 30 seconds", "Blink", {}), 41);

  std::lock_guard lock(log->mutex);
  ASSERT_EQ(log->shown.size(), 1u);
  EXPECT_EQ(log->shown[0], "Short break in 30 seconds|Blink");
}

TEST(NotificationManagerWinTest, ToastActionsReachTheCallback)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log);
  std::vector<platform::NotificationAction> actions;
  manager->SetOnAction([&actions](platform::NotificationAction action)
                       { actions.push_back(action); });
  ASSERT_TRUE(manager->Initialize());
  ASSERT_GE(manager->Show("Title", "Body", {}), 0);

  std::function<void(platform::NotificationAction)> on_action;
  {
    std::lock_guard lock(log->mutex);
    on_action = log->on_action;
  }
  ASSERT_TRUE(on_action);
  on_action(platform::NotificationAction::SkipBreak);

  ASSERT_EQ(actions.size(), 1u);
  EXPECT_EQ(actions[0], platform::NotificationAction::SkipBreak);
}

TEST(NotificationManagerWinTest, HideForwardsOnlyValidIds)
{
  auto log = std::make_shared<FakeToastLog>();
  {
    auto manager = MakeManager(log);
    ASSERT_TRUE(manager->Initialize());
    manager->Hide(-1);
    manager->Hide(41);
  }  // The destructor drains the worker queue.

  std::lock_guard lock(log->mutex);
  ASSERT_EQ(log->hidden.size(), 1u);
  EXPECT_EQ(log->hidden[0], 41);
}

TEST(NotificationManagerWinTest, ShowPassesTheButtonsToTheBackend)
{
  auto log = std::make_shared<FakeToastLog>();
  auto manager = MakeManager(log);
  ASSERT_TRUE(manager->Initialize());

  ASSERT_GE(manager->Show("Title", "Body", {.skip = false, .snooze = true}), 0);

  std::lock_guard lock(log->mutex);
  ASSERT_EQ(log->shown_actions.size(), 1u);
  EXPECT_FALSE(log->shown_actions[0].skip);
  EXPECT_TRUE(log->shown_actions[0].snooze);
}

TEST(NotificationManagerWinTest, ToastButtonsMapToSkipAndSnooze)
{
  using platform::NotificationAction;
  using platform::NotificationActionFromButton;
  const platform::ToastActions both{.skip = true, .snooze = true};

  EXPECT_EQ(NotificationActionFromButton(0, both), NotificationAction::SkipBreak);
  EXPECT_EQ(NotificationActionFromButton(1, both), NotificationAction::SnoozeBreak);
  EXPECT_EQ(NotificationActionFromButton(2, both), NotificationAction::Clicked);
  EXPECT_EQ(NotificationActionFromButton(-1, both), NotificationAction::Clicked);
}

TEST(NotificationManagerWinTest, ToastButtonsLeftOutDoNotShiftTheOthers)
{
  using platform::NotificationAction;
  using platform::NotificationActionFromButton;
  const platform::ToastActions snooze_only{.skip = false, .snooze = true};
  const platform::ToastActions skip_only{.skip = true, .snooze = false};
  const platform::ToastActions none{.skip = false, .snooze = false};

  EXPECT_EQ(NotificationActionFromButton(0, snooze_only), NotificationAction::SnoozeBreak);
  EXPECT_EQ(NotificationActionFromButton(1, snooze_only), NotificationAction::Clicked);
  EXPECT_EQ(NotificationActionFromButton(0, skip_only), NotificationAction::SkipBreak);
  EXPECT_EQ(NotificationActionFromButton(1, skip_only), NotificationAction::Clicked);
  EXPECT_EQ(NotificationActionFromButton(0, none), NotificationAction::Clicked);
}

// ============================================================================
// Start Menu shortcut repair
// ============================================================================

/// A temporary folder with two fake executables, removed at the end of the test.
class ToastShortcutTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    // A folder per test: a virus scanner can still hold the previous test's files open.
    static int counter = 0;
    dir_ = std::filesystem::temp_directory_path() /
           ("blinkbreak_shortcut_" + std::to_string(GetCurrentProcessId()) + "_" +
            std::to_string(counter++));
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
    std::filesystem::create_directories(dir_);
    old_exe_ = dir_ / "old" / "blinkbreak.exe";
    new_exe_ = dir_ / "new" / "blinkbreak.exe";
    for (const auto& exe : {old_exe_, new_exe_})
    {
      std::filesystem::create_directories(exe.parent_path());
      std::ofstream(exe) << "fake";
    }
    shortcut_ = dir_ / "BlinkBreak.lnk";
    com_ = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  }

  void TearDown() override
  {
    if (SUCCEEDED(com_))
    {
      CoUninitialize();
    }
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  /// Writes shortcut_ pointing at @p target.
  void WriteShortcut(const std::filesystem::path& target)
  {
    Microsoft::WRL::ComPtr<IShellLinkW> link;
    ASSERT_HRESULT_SUCCEEDED(
        CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)));
    ASSERT_HRESULT_SUCCEEDED(link->SetPath(target.c_str()));
    Microsoft::WRL::ComPtr<IPersistFile> file;
    ASSERT_HRESULT_SUCCEEDED(link.As(&file));
    ASSERT_HRESULT_SUCCEEDED(file->Save(shortcut_.c_str(), TRUE));
    ASSERT_TRUE(std::filesystem::exists(shortcut_));
  }

  std::filesystem::path dir_;
  std::filesystem::path old_exe_;
  std::filesystem::path new_exe_;
  std::filesystem::path shortcut_;
  HRESULT com_ = E_FAIL;
};

TEST_F(ToastShortcutTest, ShortcutToAnotherExecutableIsRemoved)
{
  WriteShortcut(old_exe_);

  EXPECT_TRUE(platform::RemoveShortcutToOtherExecutable(shortcut_, new_exe_));
  EXPECT_FALSE(std::filesystem::exists(shortcut_));
}

TEST_F(ToastShortcutTest, ShortcutToAMissingExecutableIsRemoved)
{
  WriteShortcut(old_exe_);
  std::filesystem::remove(old_exe_);

  EXPECT_TRUE(platform::RemoveShortcutToOtherExecutable(shortcut_, new_exe_));
  EXPECT_FALSE(std::filesystem::exists(shortcut_));
}

TEST_F(ToastShortcutTest, ShortcutToThisExecutableIsKept)
{
  WriteShortcut(new_exe_);

  EXPECT_FALSE(platform::RemoveShortcutToOtherExecutable(shortcut_, new_exe_));
  EXPECT_TRUE(std::filesystem::exists(shortcut_));
}

TEST_F(ToastShortcutTest, PathComparisonIgnoresCase)
{
  WriteShortcut(new_exe_);

  auto upper = new_exe_.wstring();
  std::ranges::transform(upper, upper.begin(), [](wchar_t c) { return towupper(c); });
  EXPECT_FALSE(platform::RemoveShortcutToOtherExecutable(shortcut_, upper));
  EXPECT_TRUE(std::filesystem::exists(shortcut_));
}

TEST_F(ToastShortcutTest, MissingShortcutIsLeftAlone)
{
  EXPECT_FALSE(platform::RemoveShortcutToOtherExecutable(shortcut_, new_exe_));
}

TEST_F(ToastShortcutTest, UnreadableShortcutIsKept)
{
  std::ofstream(shortcut_) << "not a shortcut";

  EXPECT_FALSE(platform::RemoveShortcutToOtherExecutable(shortcut_, new_exe_));
  EXPECT_TRUE(std::filesystem::exists(shortcut_));
}

// ============================================================================
// NotificationManagerWin with WinToast (opt-in: shows a real toast)
// ============================================================================

/// Points APPDATA at a temporary folder, so WinToast writes its Start Menu shortcut there and
/// not into the user's Start Menu.
class ScopedTestAppData
{
public:
  ScopedTestAppData()
      : dir_(std::filesystem::temp_directory_path() /
             ("blinkbreak_appdata_" + std::to_string(GetCurrentProcessId())))
  {
    if (const char* old = std::getenv("APPDATA"))
    {
      old_value_ = old;
    }
    std::filesystem::create_directories(dir_ / "Microsoft" / "Windows" / "Start Menu" / "Programs");
    _putenv_s("APPDATA", dir_.string().c_str());
  }

  ~ScopedTestAppData()
  {
    _putenv_s("APPDATA", old_value_.c_str());
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  ScopedTestAppData(const ScopedTestAppData&) = delete;
  ScopedTestAppData& operator=(const ScopedTestAppData&) = delete;

private:
  std::filesystem::path dir_;
  std::string old_value_;
};

TEST(NotificationManagerWinSystemTest, ShowsAndHidesARealToast)
{
  if (!testing::SystemTestsEnabled())
  {
    GTEST_SKIP() << "Shows a real toast; set " << testing::kSystemTestsVariable << "=1 to run it";
  }
  auto manager = platform::CreateNotificationManager();
  ASSERT_NE(manager, nullptr);
  if (!manager->IsSupported())
  {
    GTEST_SKIP() << "System does not support toast notifications.";
  }

  ScopedTestAppData appdata;
  ASSERT_TRUE(manager->Initialize());
  const int64_t id = manager->Show("BlinkBreak", "Test notification", {});
  EXPECT_GE(id, 0);
  manager->Hide(id);
}

#endif  // _WIN32

TEST(NotificationManagerTest, NotificationManagerWinCreate)
{
  auto manager = platform::CreateNotificationManager();
  EXPECT_NE(manager, nullptr);
}

TEST(NotificationManagerTest, NotificationManagerWinIsCompatible)
{
#ifndef _WIN32
  GTEST_SKIP() << "WinToast only supported on Windows.";
#else
  // Checks the Windows version only; it shows nothing.
  auto manager = platform::CreateNotificationManager();
  ASSERT_NE(manager, nullptr);
  EXPECT_TRUE(manager->IsSupported());
#endif
}

}  // namespace
}  // namespace blinkbreak
