// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file tray_icon_win.hpp
/// @brief Windows-specific system tray icon implementation.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_TRAY_ICON_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_TRAY_ICON_WIN_HPP

#include "../platform_interface.hpp"

#ifdef _WIN32

  #include <Windows.h>
  #include <shellapi.h>

  #include <functional>

namespace blinkbreak::platform
{

/// @brief Windows implementation of ITrayIcon.
///
/// The tray owns a hidden top-level window that receives the icon's callback messages, so it
/// does not depend on the Slint main window, which Slint may destroy and recreate. It is not a
/// message-only (HWND_MESSAGE) window, because those do not receive broadcasts, and the shell
/// broadcasts "TaskbarCreated" when Explorer restarts; the tray then adds its icon again.
///
/// Icons are loaded from Win32 resources embedded via the .rc file. The tray uses
/// NOTIFYICON_VERSION_4 and sizes icons with GetSystemMetrics(SM_CXSMICON).
///
/// Create, use and destroy it on one thread, which must run a message loop (the Slint UI
/// thread). The context menu is built from a copy of the items each time it opens and destroyed
/// when it closes, so SetMenu() never touches a menu that is on screen.
class TrayIconWin : public ITrayIcon
{
public:
  /// @brief Signature of Shell_NotifyIconW, replaceable in tests.
  using ShellNotifyFunction = std::function<BOOL(DWORD message, NOTIFYICONDATAW* data)>;

  /// @brief Message the shell sends to the tray window for icon events.
  static constexpr UINT kCallbackMessage = WM_USER + 1;

  /// @brief Constructs a Windows tray icon and its hidden window.
  /// @param shell_notify  Replacement for Shell_NotifyIconW, or empty to use the real one.
  explicit TrayIconWin(ShellNotifyFunction shell_notify = {});

  /// @brief Destructor - removes icon from tray and destroys the tray window.
  ~TrayIconWin() override;

  TrayIconWin(const TrayIconWin&) = delete;
  TrayIconWin& operator=(const TrayIconWin&) = delete;
  TrayIconWin(TrayIconWin&&) = delete;
  TrayIconWin& operator=(TrayIconWin&&) = delete;

  bool Show() override;
  void Hide() override;
  void SetTooltip(const std::string& tooltip) override;
  void SetMenu(const std::vector<MenuItem>& items) override;
  void SetOnClick(std::function<void()> callback) override;
  void SetOnDoubleClick(std::function<void()> callback) override;
  void SetIcon(int icon_id) override;

  /// @brief Returns the hidden window that receives the tray's messages, or nullptr if it could
  /// not be created.
  HWND WindowHandle() const { return window_; }

private:
  /// @brief Window procedure of the hidden tray window.
  static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

  /// @brief Handles a message for the tray window.
  LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

  /// @brief Adds the icon to the notification area, or updates it if the shell still has it.
  /// @return True if the shell shows the icon.
  bool AddIcon();

  /// @brief Sends the current tooltip or icon to the shell, if the icon is shown.
  /// @param changed  NIF_TIP or NIF_ICON.
  void ModifyIcon(DWORD changed);

  /// @brief Shows the context menu at the cursor and runs the chosen item's callback.
  void ShowContextMenu();

  /// @brief Loads an icon resource at the system-preferred small-icon size.
  /// @param resource_id  Resource identifier (e.g. IDI_APP_BLUE).
  /// @return Handle to the loaded icon, or nullptr on failure.
  static HICON LoadIconResource(int resource_id);

  ShellNotifyFunction shell_notify_;       ///< Shell_NotifyIconW or a test replacement.
  HWND window_;                            ///< Hidden window that receives tray callbacks.
  UINT taskbar_created_message_;           ///< Registered "TaskbarCreated" message id.
  NOTIFYICONDATAW nid_{};                  ///< Tray icon data.
  std::vector<MenuItem> menu_items_;       ///< Items for the next context menu.
  std::function<void()> on_click_;         ///< Left-click callback.
  std::function<void()> on_double_click_;  ///< Double-click callback.
  bool is_visible_;                        ///< Whether the icon should be in the tray.
  bool modify_failing_ = false;            ///< The shell rejected the last update.

  HICON icon_running_;  ///< Cached icon for running state (blue).
  HICON icon_paused_;   ///< Cached icon for paused state (yellow).

  static constexpr UINT kFirstMenuItemId = 40000;
  static constexpr int kIconPaused = 0;
  static constexpr int kIconRunning = 1;
};

}  // namespace blinkbreak::platform

#endif  // _WIN32

#endif  // BLINKBREAK_PLATFORM_WINDOWS_TRAY_ICON_WIN_HPP
