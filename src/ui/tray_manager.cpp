// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file tray_manager.cpp
/// @brief Implementation of the TrayManager class.

#include "tray_manager.hpp"

#include <cassert>
#include <cstdlib>
#include <format>
#include <utility>
#include <vector>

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
  tray_icon_->SetOnDoubleClick(
      [this]()
      {
        if (callbacks_.on_show_window)
        {
          callbacks_.on_show_window();
        }
      });

  const TrayStatus initial;
  menu_.tomorrow_starts_at = initial.tomorrow_starts_at;
  BuildMenu(menu_);
  Update(initial);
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

void TrayManager::Update(const TrayStatus& status)
{
  CheckOwnerThread("Update");
  const bool counting = status.state == State::kRunning || status.state == State::kSnoozed;

  if (counting && status.time_until_break)
  {
    const auto left = status.time_until_break->count();
    tray_icon_->SetTooltip(std::format("BlinkBreak - {} break in {:02}:{:02}",
                                       BreakTypeToString(status.next_break), left / 60, left % 60));
  }
  else
  {
    tray_icon_->SetTooltip("BlinkBreak - " + status.text);
  }
  tray_icon_->SetIcon(counting || status.state == State::kBreakActive ? 1 : 0);

  MenuState menu{
      .can_break_now = status.can_break_now,
      .shows_start = status.state == State::kIdle || status.state == State::kPaused,
      .can_start_pause = status.state != State::kBreakActive,
      .can_pause_timed = counting || status.state == State::kPaused,
      .tomorrow_starts_at = status.tomorrow_starts_at,
  };
  if (menu != menu_)
  {
    menu_ = std::move(menu);
    BuildMenu(menu_);
  }
}

void TrayManager::BuildMenu(const MenuState& state)
{
  const auto timed_pause = [this, &state](std::string text, TimedPause length)
  {
    platform::MenuItem item{.text = std::move(text), .enabled = state.can_pause_timed};
    if (callbacks_.on_timed_pause)
    {
      item.callback = [this, length] { callbacks_.on_timed_pause(length); };
    }
    return item;
  };

  const std::vector<platform::MenuItem> items{
      {.text = "Show BlinkBreak", .callback = callbacks_.on_show_window},
      {.is_separator = true},
      {.text = "Break now", .callback = callbacks_.on_break_now, .enabled = state.can_break_now},
      {.is_separator = true},
      {.text = state.shows_start ? "Start" : "Pause",
       .callback = callbacks_.on_start_pause,
       .enabled = state.can_start_pause},
      timed_pause("Pause for 30 minutes", TimedPause::kThirtyMinutes),
      timed_pause("Pause for 1 hour", TimedPause::kOneHour),
      timed_pause(std::format("Pause until tomorrow ({})", state.tomorrow_starts_at),
                  TimedPause::kUntilTomorrow),
      {.is_separator = true},
      {.text = "Settings...", .callback = callbacks_.on_settings},
      {.is_separator = true},
      {.text = "Quit", .callback = callbacks_.on_quit},
  };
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
