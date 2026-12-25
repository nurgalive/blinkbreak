// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file notification_win.hpp
/// @brief Windows toast notification implementation using WinToast.

#ifndef BLINKBREAK_PLATFORM_NOTIFICATION_WIN_HPP
#define BLINKBREAK_PLATFORM_NOTIFICATION_WIN_HPP

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

#include "platform/platform_interface.hpp"

namespace blinkbreak::platform
{

/// @brief The toast calls NotificationManagerWin makes, always on its worker thread.
///
/// The default backend uses WinToast, which shows real toasts and writes a Start Menu shortcut.
/// Tests pass a fake instead.
class IToastBackend
{
public:
  virtual ~IToastBackend() = default;

  /// @brief Whether this Windows version supports toasts. Called from any thread.
  [[nodiscard]] virtual bool IsCompatible() const = 0;

  /// @brief Registers the app with the toast system.
  /// @return True on success.
  virtual bool Initialize() = 0;

  /// @brief Shows a toast with the Skip and Snooze buttons that @p actions asks for.
  /// @param title The first line.
  /// @param message The text under it.
  /// @param actions Which buttons to show.
  /// @param on_action Called with the user's action, on a thread the backend chooses.
  /// @return The toast ID, or -1 on failure.
  virtual int64_t Show(const std::string& title, const std::string& message,
                       const ToastActions& actions,
                       std::function<void(NotificationAction)> on_action) = 0;

  /// @brief Removes a toast.
  virtual void Hide(int64_t toast_id) = 0;
};

/// @brief Maps the index of a toast button to the action it stands for.
/// @param button_index The button's position: **Skip break** comes first, then **Snooze break**,
/// leaving out the buttons the toast does not show.
/// @param actions The buttons the toast shows.
/// @return SkipBreak, SnoozeBreak, or Clicked for any other index.
[[nodiscard]] NotificationAction NotificationActionFromButton(int button_index,
                                                              const ToastActions& actions);

/// @brief Deletes a shortcut that launches an executable other than @p executable.
///
/// WinToast needs a Start Menu shortcut carrying the app's AUMI. It accepts any existing
/// shortcut with the right AUMI and never checks its target, so a shortcut written by another
/// build (for example a debug build) would keep launching that build. Deleting it lets WinToast
/// create a new one for the running executable. Initializes COM on the calling thread if needed.
/// @param shortcut The `.lnk` file.
/// @param executable The running executable.
/// @return True if the shortcut existed, pointed elsewhere and was deleted.
bool RemoveShortcutToOtherExecutable(const std::filesystem::path& shortcut,
                                     const std::filesystem::path& executable);

/// @brief Windows implementation of INotificationManager using WinToast.
class NotificationManagerWin : public INotificationManager
{
public:
  /// @brief Constructs the manager.
  /// @param backend The toast calls to use; null uses WinToast.
  explicit NotificationManagerWin(std::unique_ptr<IToastBackend> backend = nullptr);
  ~NotificationManagerWin() override;

  // Non-copyable, non-movable
  NotificationManagerWin(const NotificationManagerWin&) = delete;
  NotificationManagerWin& operator=(const NotificationManagerWin&) = delete;
  NotificationManagerWin(NotificationManagerWin&&) = delete;
  NotificationManagerWin& operator=(NotificationManagerWin&&) = delete;

  bool Initialize() override;
  int64_t Show(const std::string& title, const std::string& message,
               const ToastActions& actions) override;
  void Hide(int64_t toast_id) override;
  void SetOnAction(std::function<void(NotificationAction)> callback) override;
  [[nodiscard]] bool IsSupported() const override;

private:
  void EnsureWorker();
  void StopWorker();
  void EnqueueTask(std::function<void()> task);

  std::unique_ptr<IToastBackend> backend_;
  bool initialized_ = false;
  std::function<void(NotificationAction)> on_action_;
  mutable std::mutex mutex_;

  std::thread worker_thread_;
  std::mutex queue_mutex_;
  std::condition_variable queue_cv_;
  std::queue<std::function<void()>> tasks_;
  std::atomic<bool> worker_running_{false};
  bool worker_started_ = false;
};

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_NOTIFICATION_WIN_HPP
