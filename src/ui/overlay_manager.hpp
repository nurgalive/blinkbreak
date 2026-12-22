// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file overlay_manager.hpp
/// @brief Overlay window manager for break overlays.

#ifndef BLINKBREAK_UI_OVERLAY_MANAGER_HPP
#define BLINKBREAK_UI_OVERLAY_MANAGER_HPP

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "core/break_scheduler.hpp"
#include "platform/platform_interface.hpp"

namespace slint
{
template <typename T>
class ComponentHandle;
}

namespace blinkbreak_overlay_ui
{
class BreakOverlay;
}  // namespace blinkbreak_overlay_ui

namespace blinkbreak
{

using blinkbreak_overlay_ui::BreakOverlay;

/// @brief Manages break overlay windows across multiple monitors.
///
/// Creates one Slint BreakOverlay window per target monitor and positions
/// each window to cover the full monitor area using physical pixel
/// coordinates from Win32 monitor enumeration.
class OverlayManager
{
public:
  /// @brief Constructs an overlay manager.
  OverlayManager();

  /// @brief Destructor. Closes the overlay windows at once; call it on the UI thread.
  ~OverlayManager();

  // Non-copyable, non-movable
  OverlayManager(const OverlayManager&) = delete;
  OverlayManager& operator=(const OverlayManager&) = delete;
  OverlayManager(OverlayManager&&) = delete;
  OverlayManager& operator=(OverlayManager&&) = delete;

  /// @brief Sets the monitor manager used for multi-monitor enumeration.
  /// @param monitor_manager Shared pointer to a monitor manager.
  void SetMonitorManager(std::shared_ptr<platform::IMonitorManager> monitor_manager);

  /// @brief Sets whether overlays should appear on all monitors or primary only.
  /// @param all_monitors True for all monitors, false for primary only.
  void SetShowOnAllMonitors(bool all_monitors);

  /// @brief Gets whether overlays appear on all monitors.
  [[nodiscard]] bool GetShowOnAllMonitors() const;

  /// @brief Shows the overlay with the provided break info.
  /// @param info Break information for message and buttons.
  void Show(const BreakInfo& info);

  /// @brief Shows the overlay as it would look during the break in @p info, marked as a preview.
  /// @details Its Skip and Snooze buttons only close the preview, like the Close preview button it
  /// has as well.
  void ShowPreview(const BreakInfo& info);

  /// @brief Hides all overlay windows.
  void Hide();

  /// @brief Updates the countdown on all visible overlays.
  /// @param time_remaining Formatted time string.
  /// @param progress How much of the break has passed (0.0 - 1.0). It should change no more often
  ///        than the text, because every change redraws a part of each overlay.
  void UpdateTimeRemaining(const std::string& time_remaining, float progress);

  /// @brief Updates the break message text on all visible overlays.
  /// @param message Message to display.
  void UpdateMessage(const std::string& message);

  /// @brief Updates overlay button availability.
  /// @param can_skip Whether skip is available.
  /// @param can_snooze Whether snooze is available.
  void UpdateActions(bool can_skip, bool can_snooze);

  /// @brief Updates overlay opacity.
  /// @param opacity Background opacity (0.0 - 1.0).
  void UpdateOpacity(float opacity);

  /// @brief Updates the snooze button label.
  /// @param label Label to display (e.g., "Snooze (5 min)").
  void UpdateSnoozeLabel(const std::string& label);

  /// @brief Sets the callback for skip action.
  /// @param callback Invoked when the user clicks Skip.
  void SetOnSkip(std::function<void()> callback);

  /// @brief Sets the callback for snooze action.
  /// @param callback Invoked when the user clicks Snooze.
  void SetOnSnooze(std::function<void()> callback);

  /// @brief Sets the callback for closing a preview.
  /// @param callback Invoked when the user presses any button of a preview, or Alt+F4 in it.
  void SetOnClosePreview(std::function<void()> callback);

  /// @brief Gets whether any overlay is currently visible.
  /// @return True if visible.
  [[nodiscard]] bool IsVisible() const;

  /// @brief Gets the overlay windows, one per covered monitor. Call it on the UI thread.
  /// @return Handles to the windows; empty while no overlay is shown.
  [[nodiscard]] std::vector<slint::ComponentHandle<BreakOverlay>> GetWindows() const;

private:
  /// @brief Holds one overlay window and the monitor it covers.
  struct OverlayInstance
  {
    std::unique_ptr<slint::ComponentHandle<BreakOverlay>> handle;
    platform::MonitorInfo monitor;
  };

  /// @brief Shows a break or a preview of one.
  void ShowOverlays(const BreakInfo& info, bool preview);

  /// @brief Creates overlay instances for the configured monitors.
  /// Must be called from the Slint event loop thread.
  void CreateOverlays();

  /// @brief Applies pending properties to an overlay.
  void ApplyProperties(OverlayInstance& instance);

  /// @brief Wires callbacks to an overlay handle.
  /// @param handle The overlay window.
  /// @param preview Whether the window shows a preview. It belongs to the window, so a click on a
  ///        preview never skips a break that starts at the same moment.
  void WireCallbacks(const slint::ComponentHandle<BreakOverlay>& handle, bool preview);

  /// @brief Calls one of the callbacks below, if it is set, without holding overlay_mutex_.
  void Invoke(std::function<void()> OverlayManager::* callback);

  /// @brief Positions and sizes an overlay to cover its monitor.
  void PositionOverlay(OverlayInstance& instance);

  std::vector<OverlayInstance> overlays_;
  std::shared_ptr<platform::IMonitorManager> monitor_manager_;
  bool show_on_all_monitors_ = true;

  bool visible_ = false;
  bool pending_show_ = false;
  bool pending_preview_ = false;
  std::string pending_message_;
  std::string pending_break_type_;
  std::string pending_time_remaining_;
  float pending_progress_ = 0.0f;
  bool pending_can_skip_ = false;
  bool pending_can_snooze_ = false;
  std::string pending_snooze_label_;
  std::optional<float> pending_opacity_;
  std::function<void()> on_skip_;
  std::function<void()> on_snooze_;
  std::function<void()> on_close_preview_;
  mutable std::mutex overlay_mutex_;
};

}  // namespace blinkbreak

#endif  // BLINKBREAK_UI_OVERLAY_MANAGER_HPP
