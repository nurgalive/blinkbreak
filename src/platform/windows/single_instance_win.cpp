// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file single_instance_win.cpp
/// @brief Windows single-instance guard implementation.

#ifdef _WIN32

  #include "single_instance_win.hpp"

  #include <spdlog/spdlog.h>

namespace blinkbreak::platform
{

namespace
{

std::wstring Utf8ToWide(const std::string& text)
{
  if (text.empty())
  {
    return {};
  }
  const int size =
      MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring wide(static_cast<std::size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
  return wide;
}

}  // namespace

SingleInstanceWin::SingleInstanceWin(const std::string& name)
    : window_class_(Utf8ToWide(name) + L".Activation")
{
  const std::wstring mutex_name = L"Local\\" + Utf8ToWide(name);
  mutex_ = CreateMutexW(nullptr, FALSE, mutex_name.c_str());
  const DWORD error = GetLastError();

  if (mutex_ != nullptr && error != ERROR_ALREADY_EXISTS)
  {
    is_primary_ = true;
    CreateActivationWindow();
    return;
  }

  if (mutex_ == nullptr && error != ERROR_ACCESS_DENIED)
  {
    // Not knowing is no reason to keep the user from taking breaks.
    spdlog::warn("CreateMutexW failed for the single-instance lock, error={}; running anyway",
                 error);
    is_primary_ = true;
    CreateActivationWindow();
    return;
  }

  // ERROR_ALREADY_EXISTS, or ERROR_ACCESS_DENIED when an elevated copy created the mutex.
  if (mutex_ != nullptr)
  {
    CloseHandle(mutex_);
    mutex_ = nullptr;
  }
}

SingleInstanceWin::~SingleInstanceWin()
{
  if (window_ != nullptr)
  {
    DestroyWindow(window_);
    window_ = nullptr;
    UnregisterClassW(window_class_.c_str(), GetModuleHandleW(nullptr));
  }
  if (mutex_ != nullptr)
  {
    CloseHandle(mutex_);
    mutex_ = nullptr;
  }
}

bool SingleInstanceWin::IsPrimary() const
{
  return is_primary_;
}

bool SingleInstanceWin::ActivatePrimary()
{
  if (is_primary_)
  {
    return false;
  }

  HWND primary = FindWindowExW(HWND_MESSAGE, nullptr, window_class_.c_str(), nullptr);
  if (primary == nullptr)
  {
    return false;
  }

  // Lets the primary bring its window to the front; Windows only allows that to the process
  // that received the last input, which is this one.
  DWORD primary_process = 0;
  GetWindowThreadProcessId(primary, &primary_process);
  if (primary_process != 0)
  {
    AllowSetForegroundWindow(primary_process);
  }

  return PostMessageW(primary, kActivateMessage, 0, 0) != FALSE;
}

void SingleInstanceWin::SetOnActivate(std::function<void()> callback)
{
  on_activate_ = std::move(callback);
}

void SingleInstanceWin::CreateActivationWindow()
{
  HINSTANCE instance = GetModuleHandleW(nullptr);

  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = WindowProc;
  window_class.hInstance = instance;
  window_class.lpszClassName = window_class_.c_str();
  if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
  {
    spdlog::warn("RegisterClassExW failed for the activation window, error={}", GetLastError());
    return;
  }

  window_ = CreateWindowExW(0, window_class_.c_str(), L"BlinkBreak Activation", 0, 0, 0, 0, 0,
                            HWND_MESSAGE, nullptr, instance, this);
  if (window_ == nullptr)
  {
    spdlog::warn("CreateWindowExW failed for the activation window, error={}", GetLastError());
  }
}

LRESULT CALLBACK SingleInstanceWin::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
  if (msg == WM_NCCREATE)
  {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    return DefWindowProcW(hwnd, msg, wparam, lparam);
  }

  auto* self = reinterpret_cast<SingleInstanceWin*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == kActivateMessage && self != nullptr)
  {
    spdlog::info("Another instance was started; activating this one");
    if (self->on_activate_)
    {
      self->on_activate_();
    }
    return 0;
  }
  if (msg == WM_NCDESTROY)
  {
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

std::unique_ptr<ISingleInstance> CreateSingleInstance(const std::string& name)
{
  return std::make_unique<SingleInstanceWin>(name);
}

}  // namespace blinkbreak::platform

#endif  // _WIN32
