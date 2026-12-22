// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file tray_manager.cpp
/// @brief Implementation of the TrayManager class.

#include "tray_manager.hpp"

#include <cassert>
#include <cstdlib>
#include <format>

#include <spdlog/spdlog.h>

namespace blinkbreak
{

namespace
{

/// BLINKBREAK_DISABLE_TRAY=1 swaps the Windows tray icon for a no-op backend,
/// for example to keep the tray integration out of Dr. Memory runs. Empty and
/// "0" leave the tray enabled, like BLINKBREAK_DISABLE_DND.
bool TrayDisabledByEnvironment()
{
  const char* value = std::getenv("BLINKBREAK_DISABLE_TRAY");
  return value != nullptr && value[0] != '\0' && value[0] != '0';
}

}  // namespace

TrayManager::TrayManager(Callbacks callbacks, std::unique_ptr<platform::ITrayIcon> tray_icon)
    : tray_icon_(std::move(tray_icon)),
      callbacks_(std::move(callbacks)),
      is_running_(false),
      owner_thread_(std::this_thread::get_id())
{
  if (!tray_icon_ && TrayDisabledByEnvironment())
  {
    tray_icon_ = platform::CreateNullTrayIcon();
    enabled_ = false;
    spdlog::info("Tray icon disabled via BLINKBREAK_DISABLE_TRAY");
  }
  else if (!tray_icon_)
  {
    tray_icon_ = platform::CreateTrayIcon();
  }
  tray_icon_->SetIcon(0);

  tray_icon_->SetOnDoubleClick(
      [this]()
      {
        if (callbacks_.on_show_window)
        {
          callbacks_.on_show_window();
        }
      });

  UpdateMenu(false);
  spdlog::debug("TrayManager created");
}

TrayManager::~TrayManager()
{
  Hide();
  spdlog::debug("TrayManager destroyed");
}

bool TrayManager::Show()
{
  CheckOwnerThread("Show");
  return tray_icon_->Show();
}

void TrayManager::Hide()
{
  CheckOwnerThread("Hide");
  tray_icon_->Hide();
}

void TrayManager::UpdateStatus(bool is_running, Duration time_until_break, BreakType break_type)
{
  CheckOwnerThread("UpdateStatus");
  std::string tooltip;

  if (is_running)
  {
    auto minutes = time_until_break.count() / 60;
    auto seconds = time_until_break.count() % 60;
    tooltip = std::format("BlinkBreak - {} break in {:02}:{:02}", BreakTypeToString(break_type),
                          minutes, seconds);
  }
  else
  {
    tooltip = "BlinkBreak - Paused";
  }

  tray_icon_->SetTooltip(tooltip);
  tray_icon_->SetIcon(is_running ? 1 : 0);

  if (is_running != is_running_)
  {
    UpdateMenu(is_running);
    is_running_ = is_running;
  }
}

void TrayManager::UpdateMenu(bool is_running)
{
  CheckOwnerThread("UpdateMenu");
  std::vector<platform::MenuItem> items;
  tray_icon_->SetIcon(is_running ? 1 : 0);

  // Show window
  items.push_back(
      {.text = "Show BlinkBreak", .callback = callbacks_.on_show_window, .enabled = true});

  items.push_back({.is_separator = true});

  // Start/Pause
  items.push_back({.text = is_running ? "Pause" : "Start",
                   .callback = callbacks_.on_start_pause,
                   .enabled = true});

  items.push_back({.is_separator = true});

  // Settings
  items.push_back({.text = "Settings...", .callback = callbacks_.on_settings, .enabled = true});

  items.push_back({.is_separator = true});

  // Quit
  items.push_back({.text = "Quit", .callback = callbacks_.on_quit, .enabled = true});

  tray_icon_->SetMenu(items);
}

void TrayManager::CheckOwnerThread(const char* caller) const
{
  if (std::this_thread::get_id() != owner_thread_)
  {
    spdlog::error("TrayManager::{} called off the UI thread", caller);
    assert(false && "TrayManager must only be used on the UI thread");
  }
}

}  // namespace blinkbreak
