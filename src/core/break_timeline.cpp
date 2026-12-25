// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file break_timeline.cpp
/// @brief Implementation of the break timeline.

#include "break_timeline.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace blinkbreak
{
namespace
{

/// The smallest part of the timeline that a stretch gets.
constexpr double kMinShare = 1.0 / kMaxTimelineSteps;

/// The short breaks that are shown before the long one if there are too many of them. Fewer than
/// would fit, so that the last stretch has room to say how many are missing.
constexpr std::int64_t kShortBreaksBeforeAGap = 8;

/// A step and where it is on the timer that the timeline follows.
struct Point
{
  TimelineStep step;
  Duration position{};
};

/// The short breaks that are due before the long one.
std::int64_t CountShortBreaks(const TimelineInput& input)
{
  if (!input.short_left)
  {
    return 0;
  }
  if (!input.long_left)
  {
    return kStepsWithoutLongBreaks;
  }
  // At the same moment, the long break comes.
  const auto room = (*input.long_left - *input.short_left).count();
  if (room <= 0)
  {
    return 0;
  }
  const auto interval = std::max<std::int64_t>(input.short_interval.count(), 1);
  return (room + interval - 1) / interval;
}

/// The part of the timeline for each of @p lengths: in proportion, but at least @p smallest.
std::vector<double> Shares(const std::vector<double>& lengths, double smallest)
{
  std::vector<double> shares(lengths.size(), 0);
  std::vector<bool> is_smallest(lengths.size(), false);
  // Raising one share leaves less for the others, so that another one can become too small.
  for (bool changed = true; changed;)
  {
    changed = false;
    double room = 1;
    double total = 0;
    for (std::size_t i = 0; i < lengths.size(); ++i)
    {
      if (is_smallest[i])
      {
        room -= smallest;
      }
      else
      {
        total += lengths[i];
      }
    }
    for (std::size_t i = 0; i < lengths.size(); ++i)
    {
      shares[i] = is_smallest[i] ? smallest : room * lengths[i] / total;
      if (!is_smallest[i] && shares[i] < smallest)
      {
        is_smallest[i] = true;
        changed = true;
      }
    }
  }
  return shares;
}

/// Steady against the last digits, so that the timeline is not drawn again for nothing.
double Rounded(double share)
{
  constexpr double kSteps = 1000;
  return std::round(share * kSteps) / kSteps;
}

std::vector<Point> CollectPoints(const TimelineInput& input, int& hidden_breaks)
{
  const std::int64_t short_breaks = CountShortBreaks(input);
  const std::int64_t long_breaks = input.long_left ? 1 : 0;
  std::int64_t shown_short_breaks = short_breaks;
  if (short_breaks + long_breaks > kMaxTimelineSteps)
  {
    shown_short_breaks = kShortBreaksBeforeAGap;
  }
  hidden_breaks = static_cast<int>(short_breaks - shown_short_breaks);

  std::vector<Point> points;
  if (input.long_left && hidden_breaks == 0)
  {
    const auto room =
        static_cast<std::size_t>(kMaxTimelineSteps - shown_short_breaks - long_breaks);
    const std::size_t count = std::min(input.past.size(), room);
    for (std::size_t i = input.past.size() - count; i < input.past.size(); ++i)
    {
      const PastBreak& past = input.past[i];
      points.push_back(
          {.step = {.type = BreakType::kShort,
                    .state = past.taken ? TimelineStepState::kTaken : TimelineStepState::kSkipped,
                    .at = past.at},
           .position = past.elapsed});
    }
  }

  const std::size_t next = points.size();
  for (std::int64_t i = 0; i < shown_short_breaks; ++i)
  {
    const Duration left = *input.short_left + i * input.short_interval;
    points.push_back(
        {.step = {.type = BreakType::kShort, .at = input.now + left + i * input.short_duration},
         .position = input.elapsed + left});
  }
  if (input.long_left)
  {
    points.push_back(
        {.step = {.type = BreakType::kLong,
                  .at = input.now + *input.long_left + short_breaks * input.short_duration},
         .position = input.elapsed + *input.long_left});
  }
  if (next < points.size())
  {
    points[next].step.state = TimelineStepState::kNext;
  }
  return points;
}

}  // namespace

BreakTimeline BuildBreakTimeline(const TimelineInput& input)
{
  BreakTimeline timeline;
  const std::vector<Point> points = CollectPoints(input, timeline.hidden_breaks);
  if (points.empty())
  {
    return timeline;
  }

  std::vector<double> lengths;
  Duration previous{};
  for (const Point& point : points)
  {
    lengths.push_back(
        static_cast<double>(std::max(point.position - previous, Duration(1)).count()));
    previous = point.position;
  }
  const std::vector<double> shares =
      Shares(lengths, std::min(kMinShare, 1.0 / static_cast<double>(points.size())));

  double end = 0;
  previous = Duration::zero();
  for (std::size_t i = 0; i < points.size(); ++i)
  {
    TimelineStep step = points[i].step;
    step.start = Rounded(end);
    end += shares[i];
    step.end = i + 1 == points.size() ? 1 : Rounded(end);
    if (step.state == TimelineStepState::kNext)
    {
      const auto passed = static_cast<double>((input.elapsed - previous).count());
      step.fill = Rounded(std::clamp(passed / lengths[i], 0.0, 1.0));
    }
    else
    {
      step.fill = step.state == TimelineStepState::kLater ? 0 : 1;
    }
    timeline.steps.push_back(step);
    previous = points[i].position;
  }
  return timeline;
}

void KeepSteadyTimes(const BreakTimeline& shown, BreakTimeline& next)
{
  constexpr std::chrono::seconds kJitter{2};
  if (shown.steps.size() != next.steps.size())
  {
    return;
  }
  for (std::size_t i = 0; i < next.steps.size(); ++i)
  {
    if (std::chrono::abs(next.steps[i].at - shown.steps[i].at) <= kJitter)
    {
      next.steps[i].at = shown.steps[i].at;
    }
  }
}

}  // namespace blinkbreak
