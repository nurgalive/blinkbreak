// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file tray_manager.hpp
/// @brief System tray management.

#ifndef BLINKBREAK_UI_TRAY_MANAGER_HPP
#define BLINKBREAK_UI_TRAY_MANAGER_HPP

#include <functional>
#include <memory>
#include <thread>

#include <blinkbreak/types.hpp>

#include "platform/platform_interface.hpp"

namespace blinkbreak
{

/// @brief Manages system tray icon and menu.
///
/// Not thread-safe: construct it and call every method on the UI thread. Code on the timer or
/// idle threads relays tray updates with slint::invoke_from_event_loop. A call from another
/// thread is logged as an error and asserts in debug builds.
class TrayManager
{
public:
  /// @brief Callbacks for tray actions.
  struct Callbacks
  {
    std::function<void()> on_show_window;
    std::function<void()> on_start_pause;
    std::function<void()> on_settings;
    std::function<void()> on_quit;
  };

  /// @brief Constructs a tray manager.
  /// @param callbacks The action callbacks.
  /// @param tray_icon The icon to drive. Null picks the Windows tray icon, or the no-op icon
  ///        when BLINKBREAK_DISABLE_TRAY is set.
  explicit TrayManager(Callbacks callbacks,
                       std::unique_ptr<platform::ITrayIcon> tray_icon = nullptr);

  /// @brief Destructor.
  ~TrayManager();

  // Non-copyable, non-movable: the icon's callbacks point at this object.
  TrayManager(const TrayManager&) = delete;
  TrayManager& operator=(const TrayManager&) = delete;
  TrayManager(TrayManager&&) = delete;
  TrayManager& operator=(TrayManager&&) = delete;

  /// @brief Shows the tray icon.
  /// @return True if successful.
  bool Show();

  /// @brief Hides the tray icon.
  void Hide();

  /// @brief Whether a real tray icon is used.
  /// @return False when BLINKBREAK_DISABLE_TRAY replaced it with the no-op icon.
  [[nodiscard]] bool IsEnabled() const { return enabled_; }

  /// @brief Updates the tooltip with current status.
  /// @param is_running Whether the timer is running.
  /// @param time_until_break Time until next break.
  /// @param break_type Type of next break.
  void UpdateStatus(bool is_running, Duration time_until_break, BreakType break_type);

  /// @brief Updates the menu based on current state.
  /// @param is_running Whether the timer is running.
  void UpdateMenu(bool is_running);

private:
  /// @brief Reports a call made off the thread that constructed this TrayManager.
  /// @param caller Name of the calling method, for the log.
  void CheckOwnerThread(const char* caller) const;

  std::unique_ptr<platform::ITrayIcon> tray_icon_;
  Callbacks callbacks_;
  bool is_running_;
  bool enabled_ = true;           ///< False when the no-op tray icon is used.
  std::thread::id owner_thread_;  ///< The UI thread, which constructed this object.
};

}  // namespace blinkbreak

#endif  // BLINKBREAK_UI_TRAY_MANAGER_HPP
