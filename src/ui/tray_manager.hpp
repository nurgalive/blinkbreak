// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file tray_manager.hpp
/// @brief System tray management.

#ifndef BLINKBREAK_UI_TRAY_MANAGER_HPP
#define BLINKBREAK_UI_TRAY_MANAGER_HPP

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>

#include <blinkbreak/types.hpp>

#include "core/state_machine.hpp"
#include "platform/platform_interface.hpp"

namespace blinkbreak
{

/// @brief The pauses the tray menu offers that end on their own.
enum class TimedPause
{
  kThirtyMinutes,  ///< Half an hour.
  kOneHour,        ///< An hour.
  kUntilTomorrow,  ///< Until PauseConfig::tomorrow_starts_at.
};

/// @brief What the tray icon, its tooltip and its menu show.
struct TrayStatus
{
  State state = State::kIdle;  ///< The state of the timers.
  /// The time until the next break, while the timers run.
  std::optional<Duration> time_until_break;
  BreakType next_break = BreakType::kShort;  ///< The type of the next break.
  /// What the tooltip and the menu say while there is no next break to count down to. ASCII only.
  std::string text = "Not started";
  /// Whether there is a next break, which can also be started now or skipped.
  bool can_break_now = false;
  bool allow_skip = true;  ///< Whether the settings allow skipping breaks.
  /// When a pause until tomorrow ends, as "HH:MM".
  std::string tomorrow_starts_at = "06:00";
};

/// @brief Manages system tray icon and menu.
///
/// Not thread-safe: construct it and call every method on the UI thread. Code on the timer or
/// idle threads relays tray updates with slint::invoke_from_event_loop. A call from another
/// thread is logged as an error and asserts in debug builds.
class TrayManager
{
public:
  /// @brief Callbacks for tray actions.
  struct Callbacks
  {
    std::function<void()> on_show_window;      ///< Show BlinkBreak, or a double-click on the icon.
    std::function<void()> on_break_now;        ///< Break now.
    std::function<void()> on_skip_next_break;  ///< Skip next break.
    std::function<void()> on_start_pause;      ///< Start or Pause.
    std::function<void(TimedPause)> on_timed_pause;  ///< A pause that ends by itself.
    std::function<void()> on_settings;               ///< Settings.
    std::function<void()> on_quit;                   ///< Quit.
  };

  /// @brief Constructs a tray manager.
  /// @param callbacks The action callbacks.
  /// @param tray_icon The icon to drive. Null picks the Windows tray icon, or the no-op icon
  ///        when BLINKBREAK_DISABLE_TRAY is set.
  explicit TrayManager(Callbacks callbacks,
                       std::unique_ptr<platform::ITrayIcon> tray_icon = nullptr);

  /// @brief Destructor.
  ~TrayManager();

  // Non-copyable, non-movable: the icon's callbacks point at this object.
  TrayManager(const TrayManager&) = delete;
  TrayManager& operator=(const TrayManager&) = delete;
  TrayManager(TrayManager&&) = delete;
  TrayManager& operator=(TrayManager&&) = delete;

  /// @brief Shows the tray icon.
  /// @return True if successful.
  bool Show();

  /// @brief Hides the tray icon.
  void Hide();

  /// @brief Whether a real tray icon is used.
  /// @return False when BLINKBREAK_DISABLE_TRAY replaced it with the no-op icon.
  [[nodiscard]] bool IsEnabled() const { return enabled_; }

  /// @brief Shows @p status in the icon, the tooltip and the menu.
  /// @details Cheap enough to call on every tick: the menu is only rebuilt when it changes, which
  /// is once a minute for the time until the next break.
  void Update(const TrayStatus& status);

private:
  /// @brief The part of the status the menu depends on.
  struct MenuState
  {
    std::string next_break;  ///< The time until the next break, or why there is none.
    bool can_break_now = false;
    bool shows_skip = true;
    bool shows_start = true;       ///< Start instead of Pause.
    bool can_start_pause = true;   ///< Not during a break.
    bool can_pause_timed = false;  ///< The timers run or are paused.
    std::string tomorrow_starts_at;

    bool operator==(const MenuState&) const = default;  ///< Compares every member.
  };

  /// @brief The menu state that belongs to @p status.
  [[nodiscard]] static MenuState MenuStateFor(const TrayStatus& status);

  void BuildMenu(const MenuState& state);

  /// @brief Reports a call made off the thread that constructed this TrayManager.
  /// @param caller Name of the calling method, for the log.
  void CheckOwnerThread(const char* caller) const;

  std::unique_ptr<platform::ITrayIcon> tray_icon_;
  Callbacks callbacks_;
  MenuState menu_;
  bool enabled_ = true;           ///< False when the no-op tray icon is used.
  std::thread::id owner_thread_;  ///< The UI thread, which constructed this object.
};

}  // namespace blinkbreak

#endif  // BLINKBREAK_UI_TRAY_MANAGER_HPP
