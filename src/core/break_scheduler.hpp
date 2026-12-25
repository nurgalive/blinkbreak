// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file break_scheduler.hpp
/// @brief Break scheduling logic.

#ifndef BLINKBREAK_CORE_BREAK_SCHEDULER_HPP
#define BLINKBREAK_CORE_BREAK_SCHEDULER_HPP

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <blinkbreak/types.hpp>

#include "config_types.hpp"
#include "message_provider.hpp"
#include "timer.hpp"

namespace blinkbreak
{

/// @brief Information about an upcoming or active break.
struct BreakInfo
{
  BreakType type = BreakType::kShort;  ///< Type of break.
  Duration duration{};                 ///< Duration of the break.
  std::string message;                 ///< Message to display.
  bool can_skip = false;               ///< Whether the break can be skipped.
  bool can_snooze = false;             ///< Whether the break can be snoozed.
  Duration snooze_duration{};          ///< Duration of snooze if allowed.
};

/// @brief Callback type for break events.
/// @param info Information about the break.
using BreakCallback = std::function<void(const BreakInfo& info)>;

/// @brief Callback type for warning events.
/// @param type Type of upcoming break.
/// @param time_until Time until the break starts.
using WarningCallback = std::function<void(BreakType type, Duration time_until)>;

/// @brief Schedules and manages short and long breaks.
///
/// The BreakScheduler coordinates the timing of short and long breaks,
/// ensuring they don't overlap and providing callbacks for break events.
///
/// @code
/// BreakScheduler scheduler(config.short_break, config.long_break, config.overlay);
/// scheduler.SetOnBreakStart([](const BreakInfo& info) { ... });
/// scheduler.Start();
/// @endcode
class BreakScheduler
{
public:
  /// @brief Constructs a break scheduler.
  /// @param short_break Short break configuration.
  /// @param long_break Long break configuration.
  /// @param overlay Overlay configuration (for skip/snooze settings).
  BreakScheduler(const BreakConfig& short_break, const BreakConfig& long_break,
                 const OverlayConfig& overlay);

  /// @brief Destructor.
  ~BreakScheduler();

  // Non-copyable, non-movable
  BreakScheduler(const BreakScheduler&) = delete;
  BreakScheduler& operator=(const BreakScheduler&) = delete;
  BreakScheduler(BreakScheduler&&) = delete;
  BreakScheduler& operator=(BreakScheduler&&) = delete;

  /// @brief Starts the break scheduler.
  void Start();

  /// @brief Pauses the break scheduler.
  void Pause();

  /// @brief Resumes the break scheduler.
  void Resume();

  /// @brief Resets all timers to their initial values.
  void Reset();

  /// @brief Skips the current break.
  void SkipBreak();

  /// @brief Skips the next break before it starts.
  /// @details The timers then stand as if the break had been skipped the moment it was due: the
  /// short interval starts over from there, and the long one too if it was a long break. So a
  /// short break that would have come right after a skipped long one does not come in its place.
  /// Calling it again skips one more break. The callbacks are not called.
  /// @return The type of the skipped break, or nullopt if there is no next break to skip.
  std::optional<BreakType> SkipNextBreak();

  /// @brief Puts the next break off, and everything after it.
  /// @details Both intervals get longer, as after a snooze, so the order of the breaks stays. The
  /// warning for the break comes again.
  /// @param duration By how much; nothing happens unless it is positive.
  /// @return The type of the postponed break, or nullopt if there is no next break to postpone.
  std::optional<BreakType> PostponeNextBreak(Duration duration);

  /// @brief Ends the active break without triggering the OnBreakEnd callback.
  ///
  /// Used for DND suppression, when the break was never shown. Restarts the
  /// timers like SkipBreak(): the long timer is reset only if the suppressed
  /// break was a long one. Does nothing if no break is active.
  void SuppressBreak();

  /// @brief Resets the short break timer without triggering OnBreakEnd callback.
  void ResetShortTimer();

  /// @brief Resets the long break timer without triggering OnBreakEnd callback.
  void ResetLongTimer();

  /// @brief Snoozes the current break.
  /// @param duration Optional custom snooze duration.
  void SnoozeBreak(std::optional<Duration> duration = std::nullopt);

  /// @brief Completes the current break and restarts timers.
  void CompleteBreak();

  /// @brief Starts a break of @p type now, as if its timer had run out.
  /// @details For a break the user asks for. It runs through the OnBreakStart callback like any
  /// other break, and the interval timers restart when it ends. Does nothing unless the scheduler
  /// is running, no break is active and breaks of @p type are on.
  /// @return Whether a break started.
  bool StartBreakNow(BreakType type);

  /// @brief Holds breaks back, for example during a call.
  /// @details The timers run on, but a break that is due does not start, and no warning is sent.
  /// StartBreakNow() still starts one. Does nothing if breaks are held back already.
  void HoldBreaks();

  /// @brief Lets breaks start again after HoldBreaks().
  /// @details A break that was held back, or that is due sooner than @p delay, comes after
  /// @p delay, with a warning. Does nothing if breaks are not held back.
  /// @param delay The least time until the next break.
  void ReleaseBreaks(Duration delay);

  /// @brief Gets the break that is due but held back.
  /// @return Its type, the long one if both are due, or nullopt if there is none.
  [[nodiscard]] std::optional<BreakType> GetHeldBreak() const;

  /// @brief Updates the scheduler. Call this periodically.
  /// @param delta_time Time elapsed since last update.
  void Update(DurationMs delta_time);

  /// @brief Gets the time until the next break.
  /// @return Time until next break, or nullopt if not running or if both break types are off.
  [[nodiscard]] std::optional<Duration> GetTimeUntilNextBreak() const;

  /// @brief Gets the time until the next short break.
  /// @return Time until the next short break, or nullopt if not running.
  [[nodiscard]] std::optional<Duration> GetTimeUntilShortBreak() const;

  /// @brief Gets the time until the next long break.
  /// @return Time until the next long break, or nullopt if not running.
  [[nodiscard]] std::optional<Duration> GetTimeUntilLongBreak() const;

  /// @brief Gets what is left of the short-break interval, also while the timers are paused.
  /// @return Time left on the short-break timer.
  [[nodiscard]] Duration GetShortIntervalRemaining() const;

  /// @brief Gets what is left of the long-break interval, also while the timers are paused.
  /// @return Time left on the long-break timer.
  [[nodiscard]] Duration GetLongIntervalRemaining() const;

  /// @brief Gets the effective total interval for short breaks (includes snooze extensions).
  /// @return Total short-break interval.
  [[nodiscard]] Duration GetShortIntervalTotal() const;

  /// @brief Gets the effective total interval for long breaks (includes snooze extensions).
  /// @return Total long-break interval.
  [[nodiscard]] Duration GetLongIntervalTotal() const;

  /// @brief Gets the remaining time on the active break.
  /// @return Remaining break time, or nullopt if no break is active.
  [[nodiscard]] std::optional<Duration> GetTimeUntilBreakEnds() const;

  /// @brief Gets the type of the next break.
  /// @return The type of the next scheduled break.
  [[nodiscard]] BreakType GetNextBreakType() const;

  /// @brief Gets the upcoming message for the specified break type.
  /// @param type The break type.
  /// @return The next message without advancing the rotation.
  [[nodiscard]] std::string GetUpcomingMessage(BreakType type) const;

  /// @brief Checks if a break is currently active.
  /// @return True if a break is active.
  [[nodiscard]] bool IsBreakActive() const;

  /// @brief Checks if the scheduler is running.
  /// @return True if running.
  [[nodiscard]] bool IsRunning() const;

  /// @brief Sets the callback for break start events.
  /// @param callback The callback function.
  void SetOnBreakStart(BreakCallback callback);

  /// @brief Sets the callback for break end events.
  /// @param callback The callback function.
  void SetOnBreakEnd(BreakCallback callback);

  /// @brief Sets the callback for warning events.
  /// @param callback The callback function.
  /// @param warning_time Time before break to trigger warning.
  void SetOnWarning(WarningCallback callback, Duration warning_time);

  /// @brief Updates configuration.
  /// @param short_break New short break configuration.
  /// @param long_break New long break configuration.
  /// @param overlay New overlay configuration.
  void UpdateConfig(const BreakConfig& short_break, const BreakConfig& long_break,
                    const OverlayConfig& overlay);

private:
  /// @brief Triggers a break of the specified type.
  /// @param type The type of break to trigger.
  void TriggerBreak(BreakType type);

  /// @brief Starts a break whose interval is over, unless breaks are off or held back.
  void OnIntervalOver(BreakType type);

  /// @brief Checks and triggers warnings if needed.
  void CheckWarnings();

  /// @brief Makes both intervals longer, and starts their timers again while the scheduler runs.
  void ExtendIntervals(Duration duration);

  /// @brief Restarts the interval timers after a break ends.
  /// Resets the short timer, and the long timer only after a long break.
  void RestartIntervalTimers();

  std::unique_ptr<Timer> short_timer_;   ///< Timer for short breaks.
  std::unique_ptr<Timer> long_timer_;    ///< Timer for long breaks.
  std::unique_ptr<Timer> break_timer_;   ///< Timer for break duration.
  std::unique_ptr<Timer> snooze_timer_;  ///< Timer for snooze duration.

  std::unique_ptr<MessageProvider> short_messages_;  ///< Short break messages.
  std::unique_ptr<MessageProvider> long_messages_;   ///< Long break messages.

  BreakConfig short_config_;      ///< Short break configuration.
  BreakConfig long_config_;       ///< Long break configuration.
  OverlayConfig overlay_config_;  ///< Overlay configuration.

  Duration short_interval_total_;  ///< Short-break interval with snooze extensions.
  Duration long_interval_total_;   ///< Long-break interval with snooze extensions.

  bool is_running_;              ///< Whether scheduler is running.
  bool break_active_;            ///< Whether a break is currently active.
  BreakType active_break_type_;  ///< Type of currently active break.
  bool is_holding_ = false;      ///< Whether breaks are held back.

  BreakCallback on_break_start_;  ///< Break start callback.
  BreakCallback on_break_end_;    ///< Break end callback.
  WarningCallback on_warning_;    ///< Warning callback.
  Duration warning_time_;         ///< Time before break for warning.
  bool warning_sent_;             ///< Whether warning was sent for current cycle.
};

}  // namespace blinkbreak

#endif  // BLINKBREAK_CORE_BREAK_SCHEDULER_HPP
