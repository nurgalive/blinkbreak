// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file break_timeline.hpp
/// @brief The breaks from one long break to the next, as the Timer tab draws them.

#pragma once

#include <chrono>
#include <optional>
#include <vector>

#include <blinkbreak/types.hpp>

namespace blinkbreak
{

/// @brief A short break that is over, since the last long one.
struct PastBreak
{
  std::chrono::system_clock::time_point at;  ///< When it started.
  Duration elapsed{};                        ///< What had passed of the long interval then.
  bool taken = false;                        ///< False if it was skipped or not shown.
};

/// @brief What the timeline is made from.
struct TimelineInput
{
  std::chrono::system_clock::time_point now;  ///< The time now.
  std::optional<Duration> short_left;  ///< Until the next short break; nullopt if they are off.
  std::optional<Duration> long_left;   ///< Until the next long break; nullopt if they are off.
  Duration short_interval{};           ///< Time between short breaks.
  Duration short_duration{};           ///< Length of a short break.
  /// What has passed of the long interval, or of the short one if long breaks are off.
  Duration elapsed{};
  std::vector<PastBreak> past;  ///< Oldest first. Not shown if long breaks are off.
};

/// @brief What a break on the timeline is to the user.
enum class TimelineStepState
{
  kTaken,    ///< Over, and taken.
  kSkipped,  ///< Over, but skipped or not shown.
  kNext,     ///< The next one.
  kLater     ///< After the next one.
};

/// @brief One break, with the stretch of the timeline that leads to it.
struct TimelineStep
{
  BreakType type = BreakType::kShort;                   ///< Short or long.
  TimelineStepState state = TimelineStepState::kLater;  ///< Over, next or later.
  /// When it started, or will start if nothing comes in between. Breaks before it take their time.
  std::chrono::system_clock::time_point at;
  double start = 0;  ///< Where the stretch begins, from 0 to 1.
  double end = 0;    ///< Where the stretch ends, from 0 to 1.
  double fill = 0;   ///< How much of the stretch has passed, from 0 to 1.
};

/// @brief The timeline, from the last long break to the next one.
struct BreakTimeline
{
  std::vector<TimelineStep> steps;  ///< The breaks, oldest first.
  /// Short breaks between the last two steps that there was no room for.
  int hidden_breaks = 0;
};

/// @brief The most steps on a timeline. Each one then has room for its clock time.
inline constexpr int kMaxTimelineSteps = 12;

/// @brief The short breaks that are shown if long breaks are off and the timeline has no end.
inline constexpr int kStepsWithoutLongBreaks = 4;

/// @brief Builds the timeline.
/// @details The stretches are as long as the time they stand for, but none is so short that its
/// clock time does not fit. Past breaks give way first if there are too many. Empty if both break
/// types are off.
[[nodiscard]] BreakTimeline BuildBreakTimeline(const TimelineInput& input);

/// @brief Takes over the times of @p shown that differ from @p next by no more than two seconds.
/// @details The timers count whole seconds and the clock does not, so a time close to a full
/// minute would switch between two minutes with every update.
void KeepSteadyTimes(const BreakTimeline& shown, BreakTimeline& next);

}  // namespace blinkbreak
