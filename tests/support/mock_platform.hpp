// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file mock_platform.hpp
/// @brief Mock platform components for the integration and app tests.

#ifndef BLINKBREAK_TESTS_MOCK_PLATFORM_HPP
#define BLINKBREAK_TESTS_MOCK_PLATFORM_HPP

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "platform/platform_interface.hpp"

namespace blinkbreak::testing
{

using namespace platform;

/// @brief Mock idle detector for integration testing.
///
/// Provides controllable idle simulation without real system polling.
class MockIdleDetector : public IIdleDetector
{
public:
  void Start() override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = true;
  }

  void Stop() override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
  }

  [[nodiscard]] bool IsRunning() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_;
  }

  [[nodiscard]] std::chrono::milliseconds GetIdleTime() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return simulated_idle_time_;
  }

  [[nodiscard]] bool IsIdle() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return IsAway();
  }

  void SetUserPresent(bool present) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    user_present_ = present;
  }

  /// @brief Whether the controller has said that the user is there without any input.
  [[nodiscard]] bool IsUserPresent() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return user_present_;
  }

  [[nodiscard]] std::chrono::milliseconds GetLockedTime() override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_ ? simulated_locked_time_ : std::chrono::milliseconds(0);
  }

  void SetIdleThreshold(std::chrono::seconds threshold) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    threshold_ = std::chrono::duration_cast<std::chrono::milliseconds>(threshold);
  }

  [[nodiscard]] std::chrono::seconds GetIdleThreshold() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::chrono::duration_cast<std::chrono::seconds>(threshold_);
  }

  void SetOnIdle(std::function<void()> callback) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    on_idle_ = std::move(callback);
  }

  void SetOnActive(std::function<void()> callback) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    on_active_ = std::move(callback);
  }

  // --- Test control methods ---

  /// @brief Simulates user becoming idle for a duration.
  void SimulateIdle(std::chrono::milliseconds duration)
  {
    Simulate(duration, std::chrono::milliseconds(0));
  }

  /// @brief Simulates a PC that has been locked for a duration.
  void SimulateLock(std::chrono::milliseconds duration) { Simulate(duration, duration); }

  /// @brief Simulates user activity (ends idle state and unlocks the PC).
  void SimulateActivity() { Simulate(std::chrono::milliseconds(0), std::chrono::milliseconds(0)); }

  /// @brief Manually triggers the idle callback.
  void TriggerIdleCallback()
  {
    std::function<void()> callback;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      callback = on_idle_;
    }
    if (callback)
    {
      callback();
    }
  }

  /// @brief Manually triggers the active callback.
  void TriggerActiveCallback()
  {
    std::function<void()> callback;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      callback = on_active_;
    }
    if (callback)
    {
      callback();
    }
  }

  /// @brief Advances idle time without triggering callbacks.
  void AdvanceIdleTime(std::chrono::milliseconds delta)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    simulated_idle_time_ += delta;
  }

private:
  /// Whether the user counts as idle. Hold mutex_.
  [[nodiscard]] bool IsAway() const
  {
    return simulated_locked_time_ > std::chrono::milliseconds(0) ||
           simulated_idle_time_ >= threshold_;
  }

  void Simulate(std::chrono::milliseconds idle, std::chrono::milliseconds locked)
  {
    std::function<void()> callback;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const bool was_away = IsAway();
      simulated_idle_time_ = idle;
      simulated_locked_time_ = locked;
      // Like IdleDetectorWin, a stopped detector reports nothing.
      if (running_ && was_away != IsAway())
      {
        callback = was_away ? on_active_ : on_idle_;
      }
    }
    if (callback)
    {
      callback();
    }
  }

  std::chrono::milliseconds simulated_locked_time_{0};
  bool user_present_ = false;
  mutable std::mutex mutex_;
  bool running_ = false;
  std::chrono::milliseconds simulated_idle_time_{0};
  std::chrono::milliseconds threshold_{std::chrono::minutes(5)};
  std::function<void()> on_idle_;
  std::function<void()> on_active_;
};

/// @brief Mock DND detector for integration testing.
///
/// Provides controllable DND state simulation.
class MockDndDetector : public IDndDetector
{
public:
  void Start() override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = true;
  }

  void Stop() override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
  }

  [[nodiscard]] bool IsRunning() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_;
  }

  [[nodiscard]] DndState GetState() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
  }

  [[nodiscard]] bool IsDndActive() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ != DndState::AcceptsNotifications;
  }

  [[nodiscard]] bool IsFullScreenDetected() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_ == DndState::Busy || state_ == DndState::FullScreenD3D ||
           state_ == DndState::WindowsStoreApp;
  }

  void SetOnDndChange(std::function<void(bool)> callback) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    on_change_ = std::move(callback);
  }

  void SetPollingInterval(std::chrono::milliseconds interval) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    interval_ = interval;
  }

  [[nodiscard]] std::chrono::milliseconds GetPollingInterval() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return interval_;
  }

  // --- Test control methods ---

  /// @brief Sets the DND state.
  void SetState(DndState state)
  {
    std::function<void(bool)> callback;
    bool is_dnd_active = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      bool was_active = state_ != DndState::AcceptsNotifications;
      state_ = state;
      is_dnd_active = state_ != DndState::AcceptsNotifications;
      if (was_active != is_dnd_active && on_change_)
      {
        callback = on_change_;
      }
    }
    if (callback)
    {
      callback(is_dnd_active);
    }
  }

  /// @brief Reports a full-screen Direct3D app, or no restriction.
  /// @details Like DndDetectorWin, the mock has one state: a full-screen app replaces DND.
  void SetFullScreen(bool fullscreen)
  {
    SetState(fullscreen ? DndState::FullScreenD3D : DndState::AcceptsNotifications);
  }

  /// @brief Convenience method to enable DND.
  void EnableDnd() { SetState(DndState::PresentationMode); }

  /// @brief Convenience method to disable DND.
  void DisableDnd() { SetState(DndState::AcceptsNotifications); }

private:
  mutable std::mutex mutex_;
  bool running_ = false;
  DndState state_ = DndState::AcceptsNotifications;
  std::chrono::milliseconds interval_{std::chrono::seconds(1)};
  std::function<void(bool)> on_change_;
};

/// @brief Mock notification manager for integration testing.
///
/// Records notification calls for verification.
class MockNotificationManager : public INotificationManager
{
public:
  [[nodiscard]] bool IsSupported() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return supported_;
  }

  bool Initialize() override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    initialized_ = true;
    return true;
  }

  int64_t Show(const std::string& title, const std::string& body,
               const ToastActions& actions) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_)
    {
      return -1;
    }
    ++show_count_;
    last_title_ = title;
    last_body_ = body;
    last_actions_ = actions;
    notifications_.push_back({next_id_, title, body, true});
    return next_id_++;
  }

  void Hide(int64_t id) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& notif : notifications_)
    {
      if (notif.id == id)
      {
        notif.visible = false;
        break;
      }
    }
  }

  void SetOnAction(std::function<void(NotificationAction)> callback) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    on_action_ = std::move(callback);
  }

  // --- Test control methods ---

  /// @brief Sets whether notifications are supported.
  void SetSupported(bool supported)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    supported_ = supported;
  }

  /// @brief Triggers an action callback.
  void TriggerAction(NotificationAction action)
  {
    std::function<void(NotificationAction)> callback;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      callback = on_action_;
    }
    if (callback)
    {
      callback(action);
    }
  }

  /// @brief Gets the total number of Show() calls.
  [[nodiscard]] int GetShowCount() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return show_count_;
  }

  /// @brief Gets the last notification title.
  [[nodiscard]] std::string GetLastTitle() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_title_;
  }

  /// @brief Gets the last notification body.
  [[nodiscard]] std::string GetLastBody() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_body_;
  }

  /// @brief Gets the buttons the last notification offered.
  [[nodiscard]] ToastActions GetLastActions() const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_actions_;
  }

  /// @brief Checks if a notification is currently visible.
  [[nodiscard]] bool IsVisible(int64_t id) const
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& notif : notifications_)
    {
      if (notif.id == id)
      {
        return notif.visible;
      }
    }
    return false;
  }

  /// @brief Resets all state.
  void Reset()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    show_count_ = 0;
    last_title_.clear();
    last_body_.clear();
    last_actions_ = {};
    notifications_.clear();
    next_id_ = 1;
  }

private:
  struct NotificationRecord
  {
    int64_t id;
    std::string title;
    std::string body;
    bool visible;
  };

  mutable std::mutex mutex_;
  bool supported_ = true;
  bool initialized_ = false;
  int64_t next_id_ = 1;
  int show_count_ = 0;
  std::string last_title_;
  std::string last_body_;
  ToastActions last_actions_;
  std::vector<NotificationRecord> notifications_;
  std::function<void(NotificationAction)> on_action_;
};

/// @brief Stands in for the registry entry that starts the app at sign-in.
class MockLaunchAtLogin : public ILaunchAtLogin
{
public:
  [[nodiscard]] bool IsEnabled() const override { return enabled_; }

  bool SetEnabled(bool enabled) override
  {
    ++set_calls_;
    if (!set_succeeds_)
    {
      return false;
    }
    enabled_ = enabled;
    return true;
  }

  // --- Test control methods ---

  /// @brief Changes the setting as Task Manager would, without the app.
  void SetEnabledOutside(bool enabled) { enabled_ = enabled; }

  /// @brief Makes SetEnabled() fail and leave the setting alone.
  void SetSetSucceeds(bool succeeds) { set_succeeds_ = succeeds; }

  /// @brief Gets the number of SetEnabled() calls.
  [[nodiscard]] int GetSetCalls() const { return set_calls_; }

private:
  bool enabled_ = false;
  bool set_succeeds_ = true;
  int set_calls_ = 0;
};

/// @brief Records the links the app opens instead of starting a browser.
class MockUrlOpener : public IUrlOpener
{
public:
  bool Open(const std::string& url) override
  {
    opened_.push_back(url);
    return IsOpenableUrl(url);
  }

  // --- Test control methods ---

  /// @brief Gets every URL passed to Open(), in order.
  [[nodiscard]] const std::vector<std::string>& GetOpened() const { return opened_; }

private:
  std::vector<std::string> opened_;
};

/// @brief Mock monitor manager for integration testing.
///
/// Provides configurable monitor layouts.
class MockMonitorManager : public IMonitorManager
{
public:
  MockMonitorManager()
  {
    // Default single primary monitor
    MonitorInfo m;
    m.id = 0;
    m.name = "Mock Monitor 1";
    m.x = 0;
    m.y = 0;
    m.width = 1920;
    m.height = 1080;
    m.is_primary = true;
    m.orientation = MonitorOrientation::kLandscape;
    m.dpi = 96;
    monitors_.push_back(m);
  }

  void RefreshMonitors() override
  {
    // No-op for mock
  }

  [[nodiscard]] std::vector<MonitorInfo> GetMonitors() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return monitors_;
  }

  [[nodiscard]] MonitorInfo GetPrimaryMonitor() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& m : monitors_)
    {
      if (m.is_primary)
      {
        return m;
      }
    }
    return monitors_.empty() ? MonitorInfo{} : monitors_[0];
  }

  [[nodiscard]] int GetMonitorCount() const override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(monitors_.size());
  }

  void SetOnMonitorChange(std::function<void()> callback) override
  {
    std::lock_guard<std::mutex> lock(mutex_);
    on_change_ = std::move(callback);
  }

  // --- Test control methods ---

  /// @brief Sets the monitor configuration.
  void SetMonitors(std::vector<MonitorInfo> monitors)
  {
    std::function<void()> callback;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      monitors_ = std::move(monitors);
      callback = on_change_;
    }
    if (callback)
    {
      callback();
    }
  }

  /// @brief Triggers the monitor change callback.
  void TriggerMonitorChange()
  {
    std::function<void()> callback;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      callback = on_change_;
    }
    if (callback)
    {
      callback();
    }
  }

  /// @brief Configures a dual-monitor setup.
  void SetDualMonitors()
  {
    std::vector<MonitorInfo> monitors;

    MonitorInfo m1;
    m1.id = 0;
    m1.name = "Monitor 1";
    m1.x = 0;
    m1.y = 0;
    m1.width = 1920;
    m1.height = 1080;
    m1.is_primary = true;
    m1.orientation = MonitorOrientation::kLandscape;
    m1.dpi = 96;
    monitors.push_back(m1);

    MonitorInfo m2;
    m2.id = 1;
    m2.name = "Monitor 2";
    m2.x = 1920;
    m2.y = 0;
    m2.width = 1920;
    m2.height = 1080;
    m2.is_primary = false;
    m2.orientation = MonitorOrientation::kLandscape;
    m2.dpi = 96;
    monitors.push_back(m2);

    SetMonitors(monitors);
  }

private:
  mutable std::mutex mutex_;
  std::vector<MonitorInfo> monitors_;
  std::function<void()> on_change_;
};

/// @brief Mock sound player that records what was played instead of making a sound.
class MockSoundPlayer : public ISoundPlayer
{
public:
  bool Play(std::string_view id) override
  {
    played_.emplace_back(id);
    return true;
  }

  // --- Test control methods ---

  /// @brief Gets the ids of the played sounds, oldest first.
  [[nodiscard]] const std::vector<std::string>& GetPlayed() const { return played_; }

private:
  std::vector<std::string> played_;
};

/// @brief Mock call detector for integration testing.
class MockCallDetector : public ICallDetector
{
public:
  void Start() override { running_ = true; }
  void Stop() override { running_ = false; }
  [[nodiscard]] bool IsRunning() const override { return running_; }
  [[nodiscard]] bool IsInCall() const override
  {
    return running_ &&
           std::ranges::any_of(apps_, [this](const platform::DeviceApp& app)
                               { return app.in_use && !std::ranges::contains(ignored_, app.id); });
  }
  void SetIgnoredApps(std::vector<std::string> ids) override { ignored_ = std::move(ids); }
  [[nodiscard]] std::vector<platform::DeviceApp> GetApps() const override { return apps_; }

  // --- Test control methods ---

  /// @brief Starts or ends a call with zoom.exe, as the only app.
  void SetInCall(bool in_call) { apps_ = {{.id = "zoom.exe", .in_use = in_call}}; }

  void SetApps(std::vector<platform::DeviceApp> apps) { apps_ = std::move(apps); }

private:
  bool running_ = false;
  std::vector<platform::DeviceApp> apps_;
  std::vector<std::string> ignored_;
};

/// @brief Mock tray icon for integration testing.
class MockTrayIcon : public ITrayIcon
{
public:
  bool Show() override
  {
    visible_ = show_succeeds_;
    return show_succeeds_;
  }

  void Hide() override { visible_ = false; }

  void SetTooltip(const std::string& tooltip) override { tooltip_ = tooltip; }

  void SetMenu(const std::vector<MenuItem>& items) override { menu_items_ = items; }

  void SetOnClick(std::function<void()> callback) override { on_click_ = std::move(callback); }

  void SetOnDoubleClick(std::function<void()> callback) override
  {
    on_double_click_ = std::move(callback);
  }

  void SetIcon(int icon_id) override { icon_id_ = icon_id; }

  // --- Test control methods ---

  [[nodiscard]] bool IsVisible() const { return visible_; }
  [[nodiscard]] std::string GetTooltip() const { return tooltip_; }
  [[nodiscard]] const std::vector<MenuItem>& GetMenuItems() const { return menu_items_; }
  [[nodiscard]] int GetIconId() const { return icon_id_; }

  void SimulateClick()
  {
    if (on_click_)
    {
      on_click_();
    }
  }

  void SimulateDoubleClick()
  {
    if (on_double_click_)
    {
      on_double_click_();
    }
  }

  void SimulateMenuItemClick(size_t index)
  {
    if (index < menu_items_.size() && menu_items_[index].callback)
    {
      menu_items_[index].callback();
    }
  }

  /// @brief Clicks the menu item with @p text.
  /// @return False if the menu has no such item, or it is greyed out.
  bool ClickMenuItem(const std::string& text)
  {
    for (const auto& item : menu_items_)
    {
      if (!item.is_separator && item.enabled && item.text == text)
      {
        // Copy first: the callback can rebuild the menu.
        const auto callback = item.callback;
        if (callback)
        {
          callback();
        }
        return true;
      }
    }
    return false;
  }

  /// @brief Whether the menu has an item with @p text that can be clicked.
  [[nodiscard]] bool IsMenuItemEnabled(const std::string& text) const
  {
    return std::ranges::any_of(
        menu_items_, [&text](const MenuItem& item) { return item.enabled && item.text == text; });
  }

  /// @brief Gets the texts of the menu items, without separators.
  [[nodiscard]] std::vector<std::string> GetMenuTexts() const
  {
    std::vector<std::string> texts;
    for (const auto& item : menu_items_)
    {
      if (!item.is_separator)
      {
        texts.push_back(item.text);
      }
    }
    return texts;
  }

  /// @brief Makes Show() fail, like a shell that refuses the icon.
  void SetShowSucceeds(bool succeeds) { show_succeeds_ = succeeds; }

private:
  bool show_succeeds_ = true;
  bool visible_ = false;
  std::string tooltip_;
  std::vector<MenuItem> menu_items_;
  int icon_id_ = 0;
  std::function<void()> on_click_;
  std::function<void()> on_double_click_;
};

}  // namespace blinkbreak::testing

#endif  // BLINKBREAK_TESTS_MOCK_PLATFORM_HPP
