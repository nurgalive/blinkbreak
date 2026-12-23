// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

#ifdef _WIN32

  #include "tray_icon_win.hpp"

  #include <spdlog/spdlog.h>

  #include "../resources/resource.h"

namespace blinkbreak::platform
{

HICON TrayIconWin::LoadIconResource(int resource_id)
{
  const int cx = GetSystemMetrics(SM_CXSMICON);
  const int cy = GetSystemMetrics(SM_CYSMICON);

  auto* icon =
      static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resource_id),
                                    IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));

  if (!icon)
  {
    spdlog::warn("LoadImageW failed for resource id {} ({}x{}), error={}", resource_id, cx, cy,
                 GetLastError());
  }
  return icon;
}

namespace
{
constexpr GUID kTrayIconGuid = {
    0x9f6299e7, 0xe91a, 0x4aca, {0x81, 0xc6, 0xb6, 0xb8, 0x4d, 0x1f, 0x44, 0xaa}};
constexpr const wchar_t* kWindowClassName = L"BlinkBreakTrayWindow";
// With NOTIFYICON_VERSION_4, Windows shows the tooltip only when NIF_SHOWTIP asks for it. It
// expects the app to draw a popup of its own otherwise.
constexpr DWORD kModifyFlags = NIF_SHOWTIP | NIF_GUID;
constexpr DWORD kAddFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | kModifyFlags;

NOTIFYICONDATAW BuildNotifyIconData(const NOTIFYICONDATAW& source, DWORD flags)
{
  NOTIFYICONDATAW data{};
  data.cbSize = sizeof(data);
  data.hWnd = source.hWnd;
  data.uID = source.uID;
  data.uFlags = flags;
  data.uCallbackMessage = source.uCallbackMessage;
  data.hIcon = source.hIcon;
  data.uVersion = source.uVersion;
  data.guidItem = source.guidItem;
  if ((flags & NIF_TIP) != 0)
  {
    wcsncpy_s(data.szTip, source.szTip, _TRUNCATE);
  }
  return data;
}
}  // namespace

TrayIconWin::TrayIconWin(ShellNotifyFunction shell_notify)
    : shell_notify_(std::move(shell_notify)),
      window_(nullptr),
      taskbar_created_message_(RegisterWindowMessageW(L"TaskbarCreated")),
      is_visible_(false),
      icon_running_(nullptr),
      icon_paused_(nullptr)
{
  if (!shell_notify_)
  {
    shell_notify_ = [](DWORD message, NOTIFYICONDATAW* data)
    { return Shell_NotifyIconW(message, data); };
  }

  icon_running_ = LoadIconResource(IDI_APP_BLUE);
  icon_paused_ = LoadIconResource(IDI_APP_YELLOW);

  const HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSEXW window_class{};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = WindowProc;
  window_class.hInstance = instance;
  window_class.lpszClassName = kWindowClassName;
  if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
  {
    spdlog::error("RegisterClassExW failed for the tray window, error={}", GetLastError());
  }

  // A hidden top-level window, not HWND_MESSAGE: message-only windows miss the TaskbarCreated
  // broadcast. WS_EX_TOOLWINDOW keeps it out of the taskbar and Alt+Tab.
  window_ = CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClassName, L"BlinkBreak Tray", WS_POPUP, 0, 0,
                            0, 0, nullptr, nullptr, instance, this);
  if (!window_)
  {
    spdlog::error("CreateWindowExW failed for the tray window, error={}", GetLastError());
  }
  else if (taskbar_created_message_ != 0)
  {
    // Lets the message through UIPI when the app runs elevated and Explorer does not.
    ChangeWindowMessageFilterEx(window_, taskbar_created_message_, MSGFLT_ALLOW, nullptr);
  }

  ZeroMemory(&nid_, sizeof(nid_));
  nid_.cbSize = sizeof(nid_);
  nid_.hWnd = window_;
  nid_.uID = 1;
  nid_.uFlags = kAddFlags;
  nid_.uCallbackMessage = kCallbackMessage;
  nid_.uVersion = NOTIFYICON_VERSION_4;
  nid_.hIcon = icon_paused_ ? icon_paused_ : icon_running_;
  nid_.guidItem = kTrayIconGuid;
  wcscpy_s(nid_.szTip, L"BlinkBreak");

  spdlog::debug("TrayIconWin created");
}

TrayIconWin::~TrayIconWin()
{
  TrayIconWin::Hide();

  if (window_)
  {
    DestroyWindow(window_);
    window_ = nullptr;
  }
  // Fails harmlessly while another TrayIconWin still uses the class.
  UnregisterClassW(kWindowClassName, GetModuleHandleW(nullptr));

  if (icon_running_)
  {
    DestroyIcon(icon_running_);
    icon_running_ = nullptr;
  }
  if (icon_paused_)
  {
    DestroyIcon(icon_paused_);
    icon_paused_ = nullptr;
  }
  spdlog::debug("TrayIconWin destroyed");
}

bool TrayIconWin::AddIcon()
{
  auto add_data = BuildNotifyIconData(nid_, kAddFlags);
  if (!shell_notify_(NIM_ADD, &add_data))
  {
    // NIM_ADD fails when the shell still has an icon with this GUID, for example after a
    // TaskbarCreated that did not come from an Explorer restart. Update that icon instead.
    auto modify_data = BuildNotifyIconData(nid_, kAddFlags);
    if (!shell_notify_(NIM_MODIFY, &modify_data))
    {
      return false;
    }
  }

  auto version_data = BuildNotifyIconData(nid_, NIF_GUID);
  shell_notify_(NIM_SETVERSION, &version_data);
  return true;
}

void TrayIconWin::ModifyIcon(DWORD changed)
{
  if (!is_visible_)
  {
    return;
  }
  auto data = BuildNotifyIconData(nid_, changed | kModifyFlags);
  const bool failed = shell_notify_(NIM_MODIFY, &data) == FALSE;
  // Once per run of failures: the tooltip changes every second, and all of them fail while Explorer
  // restarts.
  if (failed && !modify_failing_)
  {
    spdlog::warn("Windows did not accept an update of the tray icon");
  }
  modify_failing_ = failed;
}

bool TrayIconWin::Show()
{
  if (is_visible_)
  {
    return true;
  }
  if (!window_)
  {
    spdlog::error("Tray icon cannot be shown without its window");
    return false;
  }

  if (!AddIcon())
  {
    spdlog::error("Failed to show tray icon");
    return false;
  }

  is_visible_ = true;
  spdlog::info("Tray icon shown");
  return true;
}

void TrayIconWin::Hide()
{
  if (!is_visible_)
  {
    return;
  }

  auto delete_data = BuildNotifyIconData(nid_, NIF_GUID);
  shell_notify_(NIM_DELETE, &delete_data);
  is_visible_ = false;
  spdlog::info("Tray icon hidden");
}

void TrayIconWin::SetTooltip(const std::string& tooltip)
{
  std::wstring wide_tooltip(tooltip.begin(), tooltip.end());
  decltype(nid_.szTip) new_tip = {};
  wcsncpy_s(new_tip, wide_tooltip.c_str(), _TRUNCATE);

  // The status is refreshed every 100 ms; skip the shell call when the text is unchanged.
  if (wcscmp(new_tip, nid_.szTip) == 0)
  {
    return;
  }
  wcscpy_s(nid_.szTip, new_tip);

  ModifyIcon(NIF_TIP);
}

void TrayIconWin::SetMenu(const std::vector<MenuItem>& items)
{
  menu_items_ = items;
}

void TrayIconWin::SetOnClick(std::function<void()> callback)
{
  on_click_ = std::move(callback);
}

void TrayIconWin::SetOnDoubleClick(std::function<void()> callback)
{
  on_double_click_ = std::move(callback);
}

void TrayIconWin::SetIcon(int icon_id)
{
  HICON selected_icon = nullptr;
  if (icon_id == kIconPaused)
  {
    selected_icon = icon_paused_;
  }
  else if (icon_id == kIconRunning)
  {
    selected_icon = icon_running_;
  }

  if (!selected_icon || nid_.hIcon == selected_icon)
  {
    return;
  }

  nid_.hIcon = selected_icon;
  ModifyIcon(NIF_ICON);
}

LRESULT CALLBACK TrayIconWin::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
  if (msg == WM_NCCREATE)
  {
    const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }

  auto* self = reinterpret_cast<TrayIconWin*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCDESTROY)
  {
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    if (self && self->window_ == hwnd)
    {
      self->window_ = nullptr;
      self->nid_.hWnd = nullptr;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
  }

  if (self)
  {
    return self->HandleMessage(hwnd, msg, wparam, lparam);
  }
  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

LRESULT TrayIconWin::HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
  if (msg == kCallbackMessage)
  {
    switch (LOWORD(lparam))
    {
      case WM_LBUTTONUP:
        if (on_click_)
        {
          on_click_();
        }
        return 0;
      case WM_LBUTTONDBLCLK:
        if (on_double_click_)
        {
          on_double_click_();
        }
        return 0;
      case WM_RBUTTONUP:
        ShowContextMenu();
        return 0;
      default:
        return 0;
    }
  }

  if (taskbar_created_message_ != 0 && msg == taskbar_created_message_)
  {
    // Explorer restarted and lost every tray icon. Add ours back if it should be shown; if that
    // fails, is_visible_ stays set so the next TaskbarCreated tries again.
    if (is_visible_)
    {
      if (AddIcon())
      {
        spdlog::info("Tray icon added again after the taskbar was recreated");
      }
      else
      {
        spdlog::error("Failed to add the tray icon again after the taskbar was recreated");
      }
    }
    return 0;
  }

  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void TrayIconWin::ShowContextMenu()
{
  const HWND owner = window_;
  if (menu_items_.empty() || !owner)
  {
    return;
  }

  // TrackPopupMenu runs a modal loop that keeps dispatching messages, so a queued Slint task can
  // call SetMenu() while the menu is open. Work on a copy of the items and a menu that only this
  // call owns, so that change neither destroys the open menu nor remaps the chosen command.
  const std::vector<MenuItem> items = menu_items_;
  HMENU menu = CreatePopupMenu();
  if (!menu)
  {
    spdlog::error("CreatePopupMenu failed, error={}", GetLastError());
    return;
  }

  for (size_t i = 0; i < items.size(); ++i)
  {
    const auto& item = items[i];
    if (item.is_separator)
    {
      AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
      continue;
    }

    std::wstring wide_text(item.text.begin(), item.text.end());
    UINT flags = MF_STRING;
    if (!item.enabled)
    {
      flags |= MF_GRAYED;
    }
    if (item.checked)
    {
      flags |= MF_CHECKED;
    }
    AppendMenuW(menu, flags, kFirstMenuItemId + static_cast<UINT>(i), wide_text.c_str());
  }

  POINT pt;
  GetCursorPos(&pt);

  // The owner must be the foreground window, or the menu does not close when the user clicks
  // elsewhere.
  SetForegroundWindow(owner);
  // TPM_RETURNCMD returns the chosen item ID (0 when dismissed) instead of posting WM_COMMAND.
  const auto command = static_cast<UINT>(
      TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_RETURNCMD | TPM_NONOTIFY, pt.x,
                     pt.y, 0, owner, nullptr));
  PostMessage(owner, WM_NULL, 0, 0);
  DestroyMenu(menu);

  if (command < kFirstMenuItemId)
  {
    return;
  }
  const size_t index = command - kFirstMenuItemId;
  if (index < items.size() && items[index].enabled && items[index].callback)
  {
    items[index].callback();
  }
}

std::unique_ptr<ITrayIcon> CreateTrayIcon()
{
  return std::make_unique<TrayIconWin>();
}

}  // namespace blinkbreak::platform

#endif  // _WIN32
