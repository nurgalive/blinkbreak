// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file single_instance_win.hpp
/// @brief Windows single-instance guard: a named mutex and a message-only activation window.

#ifndef BLINKBREAK_PLATFORM_WINDOWS_SINGLE_INSTANCE_WIN_HPP
#define BLINKBREAK_PLATFORM_WINDOWS_SINGLE_INSTANCE_WIN_HPP

#include "../platform_interface.hpp"

#ifdef _WIN32

  #include <Windows.h>

  #include <functional>
  #include <string>

namespace blinkbreak::platform
{

/// @brief Windows implementation of ISingleInstance.
///
/// The lock is the mutex `Local\<name>`, so it covers one logon session: another user on the
/// same machine runs their own copy. The primary also creates a message-only window of class
/// `<name>.Activation`; ActivatePrimary() finds it and posts kActivateMessage to it. That window
/// lives on the creating thread, whose message loop (the Slint event loop) dispatches the
/// message. It need not be top-level like the tray window, because it receives no broadcasts.
class SingleInstanceWin : public ISingleInstance
{
public:
  /// @brief Message posted to the primary's activation window.
  static constexpr UINT kActivateMessage = WM_APP + 1;

  /// @brief Takes the lock, or finds that another instance holds it.
  /// @param name Lock name.
  explicit SingleInstanceWin(const std::string& name);

  /// @brief Releases the lock and destroys the activation window.
  ~SingleInstanceWin() override;

  SingleInstanceWin(const SingleInstanceWin&) = delete;
  SingleInstanceWin& operator=(const SingleInstanceWin&) = delete;
  SingleInstanceWin(SingleInstanceWin&&) = delete;
  SingleInstanceWin& operator=(SingleInstanceWin&&) = delete;

  [[nodiscard]] bool IsPrimary() const override;
  bool ActivatePrimary() override;
  void SetOnActivate(std::function<void()> callback) override;

  /// @brief The activation window, for tests. Null in a secondary instance.
  [[nodiscard]] HWND GetWindowHandle() const { return window_; }

private:
  static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

  void CreateActivationWindow();

  std::wstring window_class_;
  HANDLE mutex_ = nullptr;
  HWND window_ = nullptr;
  bool is_primary_ = false;
  std::function<void()> on_activate_;
};

}  // namespace blinkbreak::platform

#endif  // _WIN32

#endif  // BLINKBREAK_PLATFORM_WINDOWS_SINGLE_INSTANCE_WIN_HPP
