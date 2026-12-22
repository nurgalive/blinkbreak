// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file overlay_manager.cpp
/// @brief Implementation of the OverlayManager class with multi-monitor support.

#include "overlay_manager.hpp"

#include <slint.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

#include <spdlog/spdlog.h>

#include "overlay.h"
#include "ui_thread.hpp"

namespace blinkbreak
{
namespace
{

std::string FormatDuration(Duration duration)
{
  const auto total_seconds = std::max<std::int64_t>(0, static_cast<std::int64_t>(duration.count()));
  const auto minutes = total_seconds / 60;
  const auto seconds = total_seconds % 60;
  return std::format("{:02}:{:02}", minutes, seconds);
}

slint::SharedString ToSharedString(const std::string& value)
{
  return slint::SharedString(value);
}

}  // namespace

OverlayManager::OverlayManager() = default;

OverlayManager::~OverlayManager()
{
  // Not Hide(): a task posted to the event loop would run after this object is gone, if the
  // loop runs again at all.
  std::lock_guard lock(overlay_mutex_);
  for (auto& instance : overlays_)
  {
    (*instance.handle)->hide();
  }
  overlays_.clear();
}

void OverlayManager::SetMonitorManager(std::shared_ptr<platform::IMonitorManager> monitor_manager)
{
  std::lock_guard lock(overlay_mutex_);
  monitor_manager_ = std::move(monitor_manager);
}

void OverlayManager::SetShowOnAllMonitors(bool all_monitors)
{
  std::lock_guard lock(overlay_mutex_);
  show_on_all_monitors_ = all_monitors;
  spdlog::info("OverlayManager: show_on_all_monitors = {}", all_monitors);
}

bool OverlayManager::GetShowOnAllMonitors() const
{
  std::lock_guard lock(overlay_mutex_);
  return show_on_all_monitors_;
}

void OverlayManager::Show(const BreakInfo& info)
{
  ShowOverlays(info, false);
}

void OverlayManager::ShowPreview(const BreakInfo& info)
{
  ShowOverlays(info, true);
}

void OverlayManager::ShowOverlays(const BreakInfo& info, bool preview)
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_show_ = true;
    pending_preview_ = preview;
    pending_message_ = info.message;
    pending_break_type_ = std::string(BreakTypeToString(info.type));
    pending_time_remaining_ = FormatDuration(info.duration);
    pending_progress_ = 0.0f;
    pending_can_skip_ = info.can_skip;
    pending_can_snooze_ = info.can_snooze;
    if (info.can_snooze && info.snooze_duration > Duration::zero())
    {
      const auto minutes = std::max<std::int64_t>(1, (info.snooze_duration.count() + 59) / 60);
      pending_snooze_label_ = std::format("Snooze ({} min)", minutes);
    }
    else
    {
      pending_snooze_label_.clear();
    }
  }

  PostToUiThread(
      [this]()
      {
        CreateOverlays();

        std::lock_guard lock(overlay_mutex_);
        for (auto& instance : overlays_)
        {
          ApplyProperties(instance);
          PositionOverlay(instance);
          (*instance.handle)->show();
        }
        visible_ = !overlays_.empty();
        pending_show_ = false;
      });
}

void OverlayManager::Hide()
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_show_ = false;
  }

  PostToUiThread(
      [this]()
      {
        {
          std::lock_guard lock(overlay_mutex_);
          for (auto& instance : overlays_)
          {
            (*instance.handle)->hide();
          }
          overlays_.clear();
          visible_ = false;
        }
      });
}

void OverlayManager::UpdateTimeRemaining(const std::string& time_remaining, float progress)
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_time_remaining_ = time_remaining;
    pending_progress_ = progress;
    if (overlays_.empty())
    {
      return;
    }
  }

  PostToUiThread(
      [this]()
      {
        std::lock_guard lock(overlay_mutex_);
        for (auto& instance : overlays_)
        {
          auto handle = *instance.handle;
          handle->set_time_remaining(ToSharedString(pending_time_remaining_));
          handle->set_progress(pending_progress_);
        }
      });
}

void OverlayManager::UpdateMessage(const std::string& message)
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_message_ = message;
    if (overlays_.empty())
    {
      return;
    }
  }

  PostToUiThread(
      [this]()
      {
        std::lock_guard lock(overlay_mutex_);
        for (auto& instance : overlays_)
        {
          auto handle = *instance.handle;
          handle->set_message(ToSharedString(pending_message_));
        }
      });
}

void OverlayManager::UpdateActions(bool can_skip, bool can_snooze)
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_can_skip_ = can_skip;
    pending_can_snooze_ = can_snooze;
    if (overlays_.empty())
    {
      return;
    }
  }

  PostToUiThread(
      [this]()
      {
        std::lock_guard lock(overlay_mutex_);
        for (auto& instance : overlays_)
        {
          auto handle = *instance.handle;
          handle->set_can_skip(pending_can_skip_);
          handle->set_can_snooze(pending_can_snooze_);
        }
      });
}

void OverlayManager::UpdateOpacity(float opacity)
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_opacity_ = opacity;
    if (overlays_.empty())
    {
      return;
    }
  }

  PostToUiThread(
      [this]()
      {
        std::lock_guard lock(overlay_mutex_);
        if (!pending_opacity_)
        {
          return;
        }
        const float opa = std::clamp(*pending_opacity_, 0.0f, 1.0f);
        for (auto& instance : overlays_)
        {
          auto handle = *instance.handle;
          handle->set_overlay_opacity(opa);
        }
        // pending_opacity_ stays: a break that starts during a preview replaces these windows.
      });
}

void OverlayManager::UpdateSnoozeLabel(const std::string& label)
{
  {
    std::lock_guard lock(overlay_mutex_);
    pending_snooze_label_ = label;
    if (overlays_.empty())
    {
      return;
    }
  }

  PostToUiThread(
      [this]()
      {
        std::lock_guard lock(overlay_mutex_);
        if (pending_snooze_label_.empty())
        {
          return;
        }
        for (auto& instance : overlays_)
        {
          auto handle = *instance.handle;
          handle->set_snooze_label(ToSharedString(pending_snooze_label_));
        }
      });
}

void OverlayManager::SetOnSkip(std::function<void()> callback)
{
  std::lock_guard lock(overlay_mutex_);
  on_skip_ = std::move(callback);
}

void OverlayManager::SetOnSnooze(std::function<void()> callback)
{
  std::lock_guard lock(overlay_mutex_);
  on_snooze_ = std::move(callback);
}

void OverlayManager::SetOnClosePreview(std::function<void()> callback)
{
  std::lock_guard lock(overlay_mutex_);
  on_close_preview_ = std::move(callback);
}

bool OverlayManager::IsVisible() const
{
  std::lock_guard lock(overlay_mutex_);
  return visible_;
}

std::vector<slint::ComponentHandle<BreakOverlay>> OverlayManager::GetWindows() const
{
  std::lock_guard lock(overlay_mutex_);
  std::vector<slint::ComponentHandle<BreakOverlay>> windows;
  windows.reserve(overlays_.size());
  for (const auto& instance : overlays_)
  {
    windows.push_back(*instance.handle);
  }
  return windows;
}

void OverlayManager::CreateOverlays()
{
  // Clear existing overlays.
  for (auto& instance : overlays_)
  {
    (*instance.handle)->hide();
  }
  overlays_.clear();

  // Determine target monitors.
  std::vector<platform::MonitorInfo> targets;
  bool preview = false;

  {
    std::lock_guard lock(overlay_mutex_);
    preview = pending_preview_;
    if (monitor_manager_)
    {
      monitor_manager_->RefreshMonitors();
      if (show_on_all_monitors_)
      {
        targets = monitor_manager_->GetMonitors();
      }
      else
      {
        targets.push_back(monitor_manager_->GetPrimaryMonitor());
      }
    }
  }

  // Fallback: if no monitors, create a single fullscreen overlay.
  if (targets.empty())
  {
    spdlog::warn("OverlayManager: no monitors detected, using single fullscreen overlay");
    platform::MonitorInfo fallback{};
    fallback.id = 0;
    fallback.name = "fallback";
    fallback.is_primary = true;
    targets.push_back(fallback);
  }

  spdlog::info("OverlayManager: creating {} overlay window(s)", targets.size());

  for (auto& monitor : targets)
  {
    OverlayInstance instance{};
    instance.handle =
        std::make_unique<slint::ComponentHandle<BreakOverlay>>(BreakOverlay::create());
    instance.monitor = std::move(monitor);

    WireCallbacks(*instance.handle, preview);
    overlays_.push_back(std::move(instance));
  }
}

void OverlayManager::ApplyProperties(OverlayInstance& instance)
{
  auto handle = *instance.handle;
  handle->set_message(ToSharedString(pending_message_));
  handle->set_break_type(ToSharedString(pending_break_type_));
  handle->set_time_remaining(ToSharedString(pending_time_remaining_));
  handle->set_progress(pending_progress_);
  handle->set_preview(pending_preview_);
  handle->set_can_skip(pending_can_skip_);
  handle->set_can_snooze(pending_can_snooze_);
  if (!pending_snooze_label_.empty())
  {
    handle->set_snooze_label(ToSharedString(pending_snooze_label_));
  }
  if (pending_opacity_)
  {
    handle->set_overlay_opacity(std::clamp(*pending_opacity_, 0.0f, 1.0f));
  }
}

void OverlayManager::WireCallbacks(const slint::ComponentHandle<BreakOverlay>& handle, bool preview)
{
  const auto on_skip = preview ? &OverlayManager::on_close_preview_ : &OverlayManager::on_skip_;
  const auto on_snooze = preview ? &OverlayManager::on_close_preview_ : &OverlayManager::on_snooze_;
  handle->on_skip_clicked([this, on_skip] { Invoke(on_skip); });
  handle->on_snooze_clicked([this, on_snooze] { Invoke(on_snooze); });
  handle->on_close_preview_clicked([this] { Invoke(&OverlayManager::on_close_preview_); });

  // Alt+F4, or Close in the taskbar. Slint would hide this one window, which ends the break screen
  // on its monitor even when skipping is not allowed. It does not skip the break either: like Enter
  // and Space, it can be meant for the app that was in front when the break started.
  handle->window().on_close_requested(
      [this, preview]
      {
        if (preview)
        {
          Invoke(&OverlayManager::on_close_preview_);
        }
        else
        {
          spdlog::debug("OverlayManager: ignoring a request to close the break screen");
        }
        return slint::CloseRequestResponse::KeepWindowShown;
      });
}

void OverlayManager::Invoke(std::function<void()> OverlayManager::* callback)
{
  std::function<void()> copy;
  {
    std::lock_guard lock(overlay_mutex_);
    copy = this->*callback;
  }
  if (copy)
  {
    copy();
  }
}

void OverlayManager::PositionOverlay(OverlayInstance& instance)
{
  const auto& mon = instance.monitor;
  auto handle = *instance.handle;

  if (mon.width <= 0 || mon.height <= 0)
  {
    // Fallback: use fullscreen mode for unknown geometry.
    spdlog::debug("OverlayManager: monitor '{}' has no geometry, using fullscreen", mon.name);
    handle->window().set_fullscreen(true);
    return;
  }

  // Position the overlay window to exactly cover the monitor.
  spdlog::debug("OverlayManager: positioning overlay on '{}' at ({},{}) {}x{} orientation={}",
                mon.name, mon.x, mon.y, mon.width, mon.height,
                platform::OrientationToString(mon.orientation));

  // Slint's set_position/set_size use physical pixels, which is what Win32 gives us.
  handle->window().set_position(slint::PhysicalPosition({mon.x, mon.y}));
  handle->window().set_size(
      slint::PhysicalSize({static_cast<uint32_t>(mon.width), static_cast<uint32_t>(mon.height)}));

  // After setting position and size, set fullscreen to ensure window flags
  // (always-on-top, no frame) work correctly with the WM.
  handle->window().set_fullscreen(true);
}

}  // namespace blinkbreak
