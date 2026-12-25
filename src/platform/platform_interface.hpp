// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file platform_interface.hpp
/// @brief Platform abstraction interfaces.

#ifndef BLINKBREAK_PLATFORM_INTERFACE_HPP
#define BLINKBREAK_PLATFORM_INTERFACE_HPP

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace blinkbreak::platform
{

/// @brief Menu item for system tray context menu.
struct MenuItem
{
  std::string text;                ///< Display text.
  std::function<void()> callback;  ///< Action callback.
  bool enabled = true;             ///< Whether item is enabled.
  bool checked = false;            ///< Whether item is checked.
  bool is_separator = false;       ///< Whether this is a separator.
};

/// @brief Interface for system tray functionality.
///
/// Implementations are not thread-safe. Create and use them on the UI thread; the click and menu
/// callbacks run on that thread too.
class ITrayIcon
{
public:
  virtual ~ITrayIcon() = default;

  /// @brief Shows the tray icon.
  /// @return True if successful.
  virtual bool Show() = 0;

  /// @brief Hides the tray icon.
  virtual void Hide() = 0;

  /// @brief Sets the tooltip text.
  /// @param tooltip The tooltip text.
  virtual void SetTooltip(const std::string& tooltip) = 0;

  /// @brief Sets the context menu items.
  /// @param items The menu items.
  virtual void SetMenu(const std::vector<MenuItem>& items) = 0;

  /// @brief Sets the callback for left-click.
  /// @param callback The callback function.
  virtual void SetOnClick(std::function<void()> callback) = 0;

  /// @brief Sets the callback for double-click.
  /// @param callback The callback function.
  virtual void SetOnDoubleClick(std::function<void()> callback) = 0;

  /// @brief Updates the icon (e.g., to show different states).
  /// @param icon_id Identifier for the icon state.
  virtual void SetIcon(int icon_id) = 0;
};

/// @brief Creates platform-specific tray icon implementation.
/// @return Unique pointer to the tray icon implementation.
std::unique_ptr<ITrayIcon> CreateTrayIcon();

/// @brief Creates a tray icon that does nothing and never touches the OS.
///
/// TrayManager uses it when `BLINKBREAK_DISABLE_TRAY` is set, for example to
/// keep the tray integration out of Dr. Memory runs. Show() always succeeds.
/// @return Unique pointer to the no-op tray icon.
std::unique_ptr<ITrayIcon> CreateNullTrayIcon();

// ─────────────────────────────────────────────────────────────────────────────
// Monitor Management
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Display orientation.
enum class MonitorOrientation
{
  kLandscape,         ///< Normal landscape (0°).
  kPortrait,          ///< Portrait (90°).
  kLandscapeFlipped,  ///< Landscape flipped (180°).
  kPortraitFlipped,   ///< Portrait flipped (270°).
};

/// @brief Converts a MonitorOrientation to a human-readable string.
[[nodiscard]] constexpr const char* OrientationToString(MonitorOrientation o)
{
  switch (o)
  {
    case MonitorOrientation::kLandscape:
      return "Landscape";
    case MonitorOrientation::kPortrait:
      return "Portrait";
    case MonitorOrientation::kLandscapeFlipped:
      return "Landscape (flipped)";
    case MonitorOrientation::kPortraitFlipped:
      return "Portrait (flipped)";
  }
  return "Unknown";
}

/// @brief Information about a display monitor.
struct MonitorInfo
{
  int id = 0;               ///< Monitor identifier (index).
  std::string name;         ///< Display device name.
  int x = 0;                ///< Left edge in virtual-screen pixels.
  int y = 0;                ///< Top edge in virtual-screen pixels.
  int width = 0;            ///< Width in pixels.
  int height = 0;           ///< Height in pixels.
  bool is_primary = false;  ///< Whether this is the primary monitor.
  MonitorOrientation orientation = MonitorOrientation::kLandscape;  ///< Landscape or portrait.
  unsigned int dpi = 96;                                            ///< Effective DPI.
};

/// @brief Interface for monitor management.
class IMonitorManager
{
public:
  virtual ~IMonitorManager() = default;

  /// @brief Refreshes the internal monitor list from the OS.
  virtual void RefreshMonitors() = 0;

  /// @brief Gets all connected monitors.
  /// @return Vector of MonitorInfo structs.
  [[nodiscard]] virtual std::vector<MonitorInfo> GetMonitors() const = 0;

  /// @brief Gets the primary monitor.
  /// @return Primary monitor info.
  [[nodiscard]] virtual MonitorInfo GetPrimaryMonitor() const = 0;

  /// @brief Gets the number of connected monitors.
  /// @return Monitor count.
  [[nodiscard]] virtual int GetMonitorCount() const = 0;

  /// @brief Registers a callback invoked when the monitor configuration changes.
  /// @param callback The callback (called from any thread).
  virtual void SetOnMonitorChange(std::function<void()> callback) = 0;
};

/// @brief Creates platform-specific monitor manager implementation.
/// @return Unique pointer to the monitor manager implementation.
std::unique_ptr<IMonitorManager> CreateMonitorManager();

// ─────────────────────────────────────────────────────────────────────────────
// Idle Detection
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Interface for idle detection.
///
/// Monitors user activity and provides callbacks when the user becomes idle
/// or returns to active state. The idle threshold determines how long the user
/// must be inactive before being considered idle.
class IIdleDetector
{
public:
  virtual ~IIdleDetector() = default;

  /// @brief Starts monitoring for idle state.
  virtual void Start() = 0;

  /// @brief Stops monitoring.
  virtual void Stop() = 0;

  /// @brief Checks if the detector is currently monitoring.
  /// @return True if monitoring is active.
  [[nodiscard]] virtual bool IsRunning() const = 0;

  /// @brief Gets current idle time in milliseconds.
  /// @return The duration since last user input, or since the PC was locked if that is longer.
  [[nodiscard]] virtual std::chrono::milliseconds GetIdleTime() const = 0;

  /// @brief Gets how long the PC has been locked.
  /// @return The duration, or zero while the PC is not locked or monitoring is not active. Right
  /// after the PC slept, this is already up to date.
  [[nodiscard]] virtual std::chrono::milliseconds GetLockedTime() = 0;

  /// @brief Tells the detector that the user is there, even without any input, as in a call.
  /// @details The idle time then stays zero, unless the PC is locked, and counts from the moment
  /// this ends.
  /// @param present Whether the user is known to be there.
  virtual void SetUserPresent(bool present) = 0;

  /// @brief Checks if the user is currently considered idle.
  /// @return True if idle time exceeds the configured threshold or the PC is locked.
  [[nodiscard]] virtual bool IsIdle() const = 0;

  /// @brief Sets the idle threshold duration.
  /// @param threshold Duration of inactivity before user is considered idle.
  virtual void SetIdleThreshold(std::chrono::seconds threshold) = 0;

  /// @brief Gets the current idle threshold.
  /// @return The configured idle threshold.
  [[nodiscard]] virtual std::chrono::seconds GetIdleThreshold() const = 0;

  /// @brief Sets callback for when user becomes idle.
  /// @param callback Function called when user transitions to idle state.
  virtual void SetOnIdle(std::function<void()> callback) = 0;

  /// @brief Sets callback for when user becomes active.
  /// @param callback Function called when user transitions to active state.
  virtual void SetOnActive(std::function<void()> callback) = 0;
};

/// @brief Creates platform-specific idle detector implementation.
/// @return Unique pointer to the idle detector implementation.
std::unique_ptr<IIdleDetector> CreateIdleDetector();

// ─────────────────────────────────────────────────────────────────────────────
// Notifications
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Describes the user's response to a toast notification.
enum class NotificationAction
{
  Clicked,     ///< User clicked the notification body.
  Dismissed,   ///< User dismissed or notification timed out.
  SkipBreak,   ///< User clicked the "Skip break" action button.
  SnoozeBreak  ///< User clicked the "Snooze break" action button.
};

/// @brief The action buttons a toast offers.
struct ToastActions
{
  bool skip = true;    ///< A "Skip break" button.
  bool snooze = true;  ///< A "Snooze break" button.
};

/// @brief Interface for managing OS toast notifications.
class INotificationManager
{
public:
  virtual ~INotificationManager() = default;

  /// @brief Initializes the notification backend.
  /// Must be called from the main (STA) thread after COM is initialized.
  /// @return True if initialization succeeded.
  virtual bool Initialize() = 0;

  /// @brief Shows a toast notification with action buttons.
  /// @param title The notification title (first line).
  /// @param message The notification body text (second line).
  /// @param actions The buttons to show.
  /// @return A non-negative toast ID on success, or -1 on failure.
  virtual int64_t Show(const std::string& title, const std::string& message,
                       const ToastActions& actions) = 0;

  /// @brief Hides (dismisses) a previously shown notification.
  /// @param toast_id The ID returned by Show().
  virtual void Hide(int64_t toast_id) = 0;

  /// @brief Sets the callback for notification action events.
  /// @param callback The callback function.
  virtual void SetOnAction(std::function<void(NotificationAction)> callback) = 0;

  /// @brief Checks whether the notification backend is available.
  /// @return True if the system supports toast notifications.
  [[nodiscard]] virtual bool IsSupported() const = 0;
};

/// @brief Factory function for creating the platform notification manager.
/// @return A unique_ptr to the platform-specific INotificationManager.
std::unique_ptr<INotificationManager> CreateNotificationManager();

// ─────────────────────────────────────────────────────────────────────────────
// Do Not Disturb Detection
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Describes the current Do Not Disturb state.
///
/// These values map to Windows QUERY_USER_NOTIFICATION_STATE values.
enum class DndState
{
  NotPresent,            ///< Screen saver, locked, or Fast User Switching active.
  Busy,                  ///< Full-screen app or Presentation Settings enabled.
  FullScreenD3D,         ///< Full-screen exclusive D3D application running.
  PresentationMode,      ///< Windows Presentation Settings explicitly enabled.
  FocusActive,           ///< Windows 11 Focus session is currently active.
  DoNotDisturbActive,    ///< Windows 11 Do Not Disturb is active.
  AcceptsNotifications,  ///< Normal state — DND is OFF, notifications allowed.
  QuietTime,             ///< Quiet Time period (first hour after login).
  WindowsStoreApp        ///< Full-screen Windows Store app (Win8+).
};

/// @brief Converts DndState to a human-readable string.
/// @param state The DND state.
/// @return String representation (e.g., "Busy", "AcceptsNotifications").
[[nodiscard]] constexpr const char* DndStateToString(DndState state)
{
  switch (state)
  {
    case DndState::NotPresent:
      return "NotPresent";
    case DndState::Busy:
      return "Busy";
    case DndState::FullScreenD3D:
      return "FullScreenD3D";
    case DndState::PresentationMode:
      return "PresentationMode";
    case DndState::FocusActive:
      return "FocusActive";
    case DndState::DoNotDisturbActive:
      return "DoNotDisturbActive";
    case DndState::AcceptsNotifications:
      return "AcceptsNotifications";
    case DndState::QuietTime:
      return "QuietTime";
    case DndState::WindowsStoreApp:
      return "WindowsStoreApp";
  }
  return "Unknown";
}

/// @brief Interface for Do Not Disturb detection.
///
/// Monitors the system's DND/Focus Assist state and provides callbacks when
/// the state changes. This allows the application to suppress break overlays
/// and notifications when the user is in a focus session, presentation mode,
/// or running a full-screen application.
class IDndDetector
{
public:
  virtual ~IDndDetector() = default;

  /// @brief Starts monitoring for DND state changes.
  virtual void Start() = 0;

  /// @brief Stops monitoring.
  virtual void Stop() = 0;

  /// @brief Checks if the detector is currently monitoring.
  /// @return True if monitoring is active.
  [[nodiscard]] virtual bool IsRunning() const = 0;

  /// @brief Gets the DND state from the latest poll, without querying the OS.
  ///
  /// Safe to call from any thread and never blocks. Returns AcceptsNotifications while the
  /// detector is stopped.
  /// @return The current DndState enum value.
  [[nodiscard]] virtual DndState GetState() const = 0;

  /// @brief Checks if DND is currently active.
  ///
  /// DND is considered active for any state except AcceptsNotifications.
  /// @return True if notifications/overlays should be suppressed.
  [[nodiscard]] virtual bool IsDndActive() const = 0;

  /// @brief Checks if the current state is due to full-screen app detection.
  ///
  /// This is separate from actual DND/Focus modes. Full-screen detection
  /// (QUNS_BUSY) can trigger when maximized apps are running, which some
  /// users may not want to treat as DND.
  /// @return True if the state is Busy (full-screen app detected).
  [[nodiscard]] virtual bool IsFullScreenDetected() const = 0;

  /// @brief Sets the callback for DND state changes.
  /// @param callback Function called with (is_dnd_active) when state changes.
  virtual void SetOnDndChange(std::function<void(bool)> callback) = 0;

  /// @brief Sets the polling interval for state checks.
  /// @param interval Polling interval (default: 1 second).
  virtual void SetPollingInterval(std::chrono::milliseconds interval) = 0;

  /// @brief Gets the current polling interval.
  /// @return The configured polling interval.
  [[nodiscard]] virtual std::chrono::milliseconds GetPollingInterval() const = 0;
};

/// @brief Creates platform-specific DND detector implementation.
/// @return Unique pointer to the DND detector implementation.
std::unique_ptr<IDndDetector> CreateDndDetector();

// ─────────────────────────────────────────────────────────────────────────────
// Call Detection
// ─────────────────────────────────────────────────────────────────────────────

/// @brief An app that has used the microphone or camera.
struct DeviceApp
{
  std::string id;       ///< "zoom.exe", or the package family name of an app from the Store.
  bool in_use = false;  ///< Whether it uses one of them now.

  bool operator==(const DeviceApp&) const = default;  ///< Compares every member.
};

/// @brief Finds out whether the user is in a call: whether an app uses the microphone or camera.
class ICallDetector
{
public:
  virtual ~ICallDetector() = default;

  /// @brief Starts monitoring.
  virtual void Start() = 0;

  /// @brief Stops monitoring.
  virtual void Stop() = 0;

  /// @brief Checks if the detector is currently monitoring.
  [[nodiscard]] virtual bool IsRunning() const = 0;

  /// @brief Gets the result of the latest poll, without querying the OS.
  ///
  /// Safe to call from any thread and never blocks.
  /// @return True during a call, false while the detector is stopped.
  [[nodiscard]] virtual bool IsInCall() const = 0;

  /// @brief Sets the apps whose use of the microphone and camera is no call. Takes effect at once.
  virtual void SetIgnoredApps(std::vector<std::string> ids) = 0;

  /// @brief Gets the apps that the latest poll found, without querying the OS.
  /// @return The apps that used the microphone or camera lately, ignored ones too.
  [[nodiscard]] virtual std::vector<DeviceApp> GetApps() const = 0;
};

/// @brief Creates platform-specific call detector implementation.
/// @return Unique pointer to the call detector implementation.
std::unique_ptr<ICallDetector> CreateCallDetector();

// ─────────────────────────────────────────────────────────────────────────────
// Launch at Login
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Starts the app when the user signs in to the OS.
///
/// The OS keeps the setting, so it can change outside the app: read IsEnabled() when it is shown.
class ILaunchAtLogin
{
public:
  virtual ~ILaunchAtLogin() = default;

  /// @brief Whether the app starts when the user signs in.
  [[nodiscard]] virtual bool IsEnabled() const = 0;

  /// @brief Turns starting at sign-in on or off.
  /// @return True if the OS took the change.
  virtual bool SetEnabled(bool enabled) = 0;
};

/// @brief Creates the platform-specific launch-at-login implementation.
/// @return Unique pointer to the implementation.
std::unique_ptr<ILaunchAtLogin> CreateLaunchAtLogin();

// ─────────────────────────────────────────────────────────────────────────────
// URL Opener
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Opens a link, such as the About section's source code link, with the user's default
/// program.
class IUrlOpener
{
public:
  virtual ~IUrlOpener() = default;

  /// @brief Opens @p url in the browser, or a mailto link in the mail app.
  /// @return False if @p url is not an http, https or mailto link, or the OS could not open it.
  virtual bool Open(const std::string& url) = 0;
};

/// @brief Whether @p url is a link IUrlOpener opens: http, https or mailto.
/// @details Anything else could start a program or open a file.
[[nodiscard]] bool IsOpenableUrl(std::string_view url);

/// @brief Creates the platform-specific URL opener.
/// @return Unique pointer to the implementation.
std::unique_ptr<IUrlOpener> CreateUrlOpener();

// ─────────────────────────────────────────────────────────────────────────────
// Sound Player
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Plays the sounds that are built into the app.
class ISoundPlayer
{
public:
  virtual ~ISoundPlayer() = default;

  /// @brief Starts the sound with @p id and returns at once. A sound still playing stops.
  /// @param id The id of a sound in core/break_sounds.hpp.
  /// @return False if there is no such sound, or the OS could not play it.
  virtual bool Play(std::string_view id) = 0;
};

/// @brief Creates the platform-specific sound player.
/// @return Unique pointer to the implementation.
std::unique_ptr<ISoundPlayer> CreateSoundPlayer();

// ─────────────────────────────────────────────────────────────────────────────
// Single Instance
// ─────────────────────────────────────────────────────────────────────────────

/// @brief Keeps a second copy of the app from running in the same user session.
///
/// The first instance (the primary) holds a named lock until it is destroyed. A later instance
/// sees the lock, asks the primary to show its window with ActivatePrimary(), and exits.
/// Create and use it on the UI thread: the primary's activation callback runs there, from the
/// thread's message loop.
class ISingleInstance
{
public:
  virtual ~ISingleInstance() = default;

  /// @brief Whether this process holds the lock.
  /// @return True for the first instance.
  [[nodiscard]] virtual bool IsPrimary() const = 0;

  /// @brief Asks the primary instance to run its activation callback.
  /// @return True if the request was sent. Always false in the primary.
  virtual bool ActivatePrimary() = 0;

  /// @brief Sets what the primary does when another instance starts.
  /// @param callback Called on the thread that created this object.
  virtual void SetOnActivate(std::function<void()> callback) = 0;
};

/// @brief Takes the single-instance lock for `name`, or finds that another process holds it.
/// @param name Lock name, unique to the app. Tests pass their own name.
/// @return Unique pointer to the single-instance guard.
std::unique_ptr<ISingleInstance> CreateSingleInstance(const std::string& name);

}  // namespace blinkbreak::platform

#endif  // BLINKBREAK_PLATFORM_INTERFACE_HPP
