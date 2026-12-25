// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file break_scheduler.cpp
/// @brief Implementation of the BreakScheduler class.

#include "break_scheduler.hpp"

#include <algorithm>

#include <spdlog/spdlog.h>

namespace blinkbreak
{

BreakScheduler::BreakScheduler(const BreakConfig& short_break, const BreakConfig& long_break,
                               const OverlayConfig& overlay)
    : short_timer_(std::make_unique<Timer>(short_break.interval)),
      long_timer_(std::make_unique<Timer>(long_break.interval)),
      break_timer_(std::make_unique<Timer>(Duration::zero())),
      snooze_timer_(std::make_unique<Timer>(overlay.snooze_duration)),
      short_messages_(
          std::make_unique<MessageProvider>(short_break.messages, short_break.rotate_messages)),
      long_messages_(
          std::make_unique<MessageProvider>(long_break.messages, long_break.rotate_messages)),
      short_config_(short_break),
      long_config_(long_break),
      overlay_config_(overlay),
      short_interval_total_(short_break.interval),
      long_interval_total_(long_break.interval),
      is_running_(false),
      break_active_(false),
      active_break_type_(BreakType::kShort),
      warning_time_(Duration::zero()),
      warning_sent_(false)
{
  spdlog::info(
      "BreakScheduler config: short[enabled={}, interval={}s, duration={}s, messages={}, "
      "rotate={}] "
      "long[enabled={}, interval={}s, duration={}s, messages={}, rotate={}]",
      short_break.enabled, short_break.interval.count(), short_break.duration.count(),
      short_break.messages.size(), short_break.rotate_messages, long_break.enabled,
      long_break.interval.count(), long_break.duration.count(), long_break.messages.size(),
      long_break.rotate_messages);

  short_timer_->SetOnExpired([this]() { OnIntervalOver(BreakType::kShort); });

  long_timer_->SetOnExpired([this]() { OnIntervalOver(BreakType::kLong); });

  break_timer_->SetOnExpired([this]() { CompleteBreak(); });

  snooze_timer_->SetOnExpired([this]() { TriggerBreak(active_break_type_); });

  spdlog::debug("BreakScheduler created");
}

BreakScheduler::~BreakScheduler() = default;

void BreakScheduler::Start()
{
  if (is_running_)
  {
    return;
  }

  is_running_ = true;
  warning_sent_ = false;

  if (short_config_.enabled)
  {
    short_timer_->Start();
  }
  if (long_config_.enabled)
  {
    long_timer_->Start();
  }

  spdlog::info("BreakScheduler started");
}

void BreakScheduler::Pause()
{
  if (!is_running_)
  {
    return;
  }

  is_running_ = false;
  short_timer_->Pause();
  long_timer_->Pause();
  break_timer_->Pause();
  snooze_timer_->Pause();

  spdlog::info("BreakScheduler paused");
}

void BreakScheduler::Resume()
{
  if (is_running_)
  {
    return;
  }

  is_running_ = true;

  if (short_config_.enabled && !break_active_)
  {
    short_timer_->Start();
  }
  if (long_config_.enabled && !break_active_)
  {
    long_timer_->Start();
  }
  if (break_active_)
  {
    break_timer_->Start();
  }

  spdlog::info("BreakScheduler resumed");
}

void BreakScheduler::Reset()
{
  is_running_ = false;
  break_active_ = false;
  warning_sent_ = false;

  short_timer_->Reset();
  long_timer_->Reset();
  break_timer_->Reset();
  snooze_timer_->Reset();
  short_interval_total_ = short_config_.interval;
  long_interval_total_ = long_config_.interval;

  short_messages_->Reset();
  long_messages_->Reset();

  spdlog::info("BreakScheduler reset");
}

void BreakScheduler::SkipBreak()
{
  if (!break_active_)
  {
    spdlog::debug("No break to skip");
    return;
  }

  break_active_ = false;
  break_timer_->Reset();
  snooze_timer_->Reset();
  warning_sent_ = false;

  RestartIntervalTimers();

  spdlog::info("Break skipped");

  if (on_break_end_)
  {
    BreakInfo info{.type = active_break_type_,
                   .duration = Duration::zero(),
                   .message = "",
                   .can_skip = false,
                   .can_snooze = false,
                   .snooze_duration = Duration::zero()};
    on_break_end_(info);
  }
}

std::optional<BreakType> BreakScheduler::SkipNextBreak()
{
  const auto time_until = GetTimeUntilNextBreak();
  if (!time_until)
  {
    spdlog::debug("No next break to skip");
    return std::nullopt;
  }

  const BreakType type = GetNextBreakType();
  // The interval starts over when the skipped break would have been due.
  const auto move_past_break = [this, &time_until](Timer& timer, Duration interval, Duration& total)
  {
    const Duration extension = *time_until + interval - timer.GetRemaining();
    if (extension > Duration::zero())
    {
      timer.Extend(extension);
      total += extension;
      if (is_running_)
      {
        timer.Start();  // It has stopped if the break was held back.
      }
    }
  };
  if (short_config_.enabled)
  {
    move_past_break(*short_timer_, short_config_.interval, short_interval_total_);
  }
  if (type == BreakType::kLong)
  {
    move_past_break(*long_timer_, long_config_.interval, long_interval_total_);
  }
  warning_sent_ = false;

  spdlog::info("{} break skipped {}s before it was due", BreakTypeToString(type),
               time_until->count());
  return type;
}

std::optional<BreakType> BreakScheduler::PostponeNextBreak(Duration duration)
{
  if (duration <= Duration::zero() || !GetTimeUntilNextBreak())
  {
    spdlog::debug("No next break to postpone");
    return std::nullopt;
  }

  const BreakType type = GetNextBreakType();
  ExtendIntervals(duration);
  warning_sent_ = false;

  spdlog::info("{} break postponed by {}s", BreakTypeToString(type), duration.count());
  return type;
}

void BreakScheduler::SuppressBreak()
{
  if (!break_active_)
  {
    spdlog::debug("No break to suppress");
    return;
  }

  break_active_ = false;
  break_timer_->Reset();
  snooze_timer_->Reset();
  warning_sent_ = false;

  RestartIntervalTimers();

  // OnBreakEnd is not called: the break was never shown.
  spdlog::info("{} break suppressed", BreakTypeToString(active_break_type_));
}

void BreakScheduler::RestartIntervalTimers()
{
  if (short_config_.enabled)
  {
    short_timer_->Reset();
    short_interval_total_ = short_config_.interval;
    if (is_running_)
    {
      short_timer_->Start();
    }
  }
  if (long_config_.enabled)
  {
    // A short break keeps the progress towards the next long break.
    if (active_break_type_ == BreakType::kLong)
    {
      long_timer_->Reset();
      long_interval_total_ = long_config_.interval;
    }
    if (is_running_)
    {
      long_timer_->Start();
    }
  }
}

void BreakScheduler::ResetShortTimer()
{
  if (!short_config_.enabled)
  {
    return;
  }

  warning_sent_ = false;
  short_timer_->Reset();
  short_interval_total_ = short_config_.interval;

  const bool can_start = is_running_ && !break_active_ && !snooze_timer_->IsRunning();
  if (can_start)
  {
    short_timer_->Start();
  }

  spdlog::info("Short break timer reset");
}

void BreakScheduler::ResetLongTimer()
{
  if (!long_config_.enabled)
  {
    return;
  }

  warning_sent_ = false;
  long_timer_->Reset();
  long_interval_total_ = long_config_.interval;

  const bool can_start = is_running_ && !break_active_ && !snooze_timer_->IsRunning();
  if (can_start)
  {
    long_timer_->Start();
  }

  spdlog::info("Long break timer reset");
}

void BreakScheduler::SnoozeBreak(std::optional<Duration> duration)
{
  if (!break_active_)
  {
    spdlog::debug("No break to snooze");
    return;
  }

  break_active_ = false;
  break_timer_->Pause();
  warning_sent_ = false;

  Duration snooze_dur = duration.value_or(overlay_config_.snooze_duration);
  if (snooze_dur <= Duration::zero())
  {
    spdlog::warn("Snooze duration is non-positive; ignoring snooze");
    return;
  }

  snooze_timer_->Reset();
  ExtendIntervals(snooze_dur);

  spdlog::info("Break snoozed for {}s; timers extended", snooze_dur.count());
}

void BreakScheduler::ExtendIntervals(Duration duration)
{
  const auto extend = [this, duration](Timer& timer, Duration& total)
  {
    timer.Extend(duration);
    total += duration;
    if (is_running_)
    {
      timer.Start();
    }
  };
  if (short_config_.enabled)
  {
    extend(*short_timer_, short_interval_total_);
  }
  if (long_config_.enabled)
  {
    extend(*long_timer_, long_interval_total_);
  }
}

bool BreakScheduler::StartBreakNow(BreakType type)
{
  const BreakConfig& config = type == BreakType::kShort ? short_config_ : long_config_;
  if (!is_running_ || break_active_ || !config.enabled)
  {
    spdlog::debug("Not starting a {} break now: running={}, break_active={}, enabled={}",
                  BreakTypeToString(type), is_running_, break_active_, config.enabled);
    return false;
  }

  spdlog::info("{} break requested", BreakTypeToString(type));
  TriggerBreak(type);
  return true;
}

void BreakScheduler::CompleteBreak()
{
  if (!break_active_)
  {
    return;
  }

  break_active_ = false;
  warning_sent_ = false;

  spdlog::info("{} break completed", BreakTypeToString(active_break_type_));

  if (on_break_end_)
  {
    BreakInfo info{.type = active_break_type_,
                   .duration = active_break_type_ == BreakType::kShort ? short_config_.duration
                                                                       : long_config_.duration,
                   .message = "",
                   .can_skip = false,
                   .can_snooze = false,
                   .snooze_duration = Duration::zero()};
    on_break_end_(info);
  }

  RestartIntervalTimers();
}

void BreakScheduler::HoldBreaks()
{
  if (is_holding_)
  {
    return;
  }
  is_holding_ = true;
  spdlog::info("Holding breaks back");
}

void BreakScheduler::ReleaseBreaks(Duration delay)
{
  if (!is_holding_)
  {
    return;
  }
  is_holding_ = false;
  warning_sent_ = false;

  const auto delay_break = [this, delay](Timer& timer, Duration& total)
  {
    const Duration extension = delay - timer.GetRemaining();
    if (extension > Duration::zero())
    {
      timer.Extend(extension);
      total += extension;
      if (is_running_)
      {
        timer.Start();
      }
    }
  };
  if (short_config_.enabled)
  {
    delay_break(*short_timer_, short_interval_total_);
  }
  if (long_config_.enabled)
  {
    delay_break(*long_timer_, long_interval_total_);
  }
  spdlog::info("Breaks are no longer held back; the next one comes in {}s at the earliest",
               delay.count());
}

std::optional<BreakType> BreakScheduler::GetHeldBreak() const
{
  if (!is_holding_ || break_active_)
  {
    return std::nullopt;
  }
  if (long_config_.enabled && long_timer_->GetRemaining() == Duration::zero())
  {
    return BreakType::kLong;
  }
  if (short_config_.enabled && short_timer_->GetRemaining() == Duration::zero())
  {
    return BreakType::kShort;
  }
  return std::nullopt;
}

void BreakScheduler::Update(DurationMs delta_time)
{
  if (!is_running_)
  {
    return;
  }

  if (break_active_)
  {
    break_timer_->Update(delta_time);
  }
  else if (snooze_timer_->IsRunning())
  {
    snooze_timer_->Update(delta_time);
  }
  else
  {
    long_timer_->Update(delta_time);
    short_timer_->Update(delta_time);
    CheckWarnings();
  }
}

std::optional<Duration> BreakScheduler::GetTimeUntilNextBreak() const
{
  if (!is_running_ || break_active_ || (!short_config_.enabled && !long_config_.enabled))
  {
    return std::nullopt;
  }

  Duration short_remaining = short_config_.enabled ? short_timer_->GetRemaining() : Duration::max();
  Duration long_remaining = long_config_.enabled ? long_timer_->GetRemaining() : Duration::max();

  return std::min(short_remaining, long_remaining);
}

std::optional<Duration> BreakScheduler::GetTimeUntilShortBreak() const
{
  if (!is_running_ || break_active_ || !short_config_.enabled)
  {
    return std::nullopt;
  }

  return short_timer_->GetRemaining();
}

std::optional<Duration> BreakScheduler::GetTimeUntilLongBreak() const
{
  if (!is_running_ || break_active_ || !long_config_.enabled)
  {
    return std::nullopt;
  }

  return long_timer_->GetRemaining();
}

Duration BreakScheduler::GetShortIntervalRemaining() const
{
  return short_timer_->GetRemaining();
}

Duration BreakScheduler::GetLongIntervalRemaining() const
{
  return long_timer_->GetRemaining();
}

Duration BreakScheduler::GetShortIntervalTotal() const
{
  return short_interval_total_;
}

Duration BreakScheduler::GetLongIntervalTotal() const
{
  return long_interval_total_;
}

std::optional<Duration> BreakScheduler::GetTimeUntilBreakEnds() const
{
  if (!break_active_)
  {
    return std::nullopt;
  }

  return break_timer_->GetRemaining();
}

BreakType BreakScheduler::GetNextBreakType() const
{
  if (!short_config_.enabled)
  {
    return BreakType::kLong;
  }
  if (!long_config_.enabled)
  {
    return BreakType::kShort;
  }

  return short_timer_->GetRemaining() < long_timer_->GetRemaining() ? BreakType::kShort
                                                                    : BreakType::kLong;
}

std::string BreakScheduler::GetUpcomingMessage(BreakType type) const
{
  const MessageProvider* provider =
      type == BreakType::kShort ? short_messages_.get() : long_messages_.get();
  if (!provider)
  {
    return "Take a break";
  }

  return std::string(provider->GetCurrent());
}

bool BreakScheduler::IsBreakActive() const
{
  return break_active_;
}

bool BreakScheduler::IsRunning() const
{
  return is_running_;
}

void BreakScheduler::SetOnBreakStart(BreakCallback callback)
{
  on_break_start_ = std::move(callback);
}

void BreakScheduler::SetOnBreakEnd(BreakCallback callback)
{
  on_break_end_ = std::move(callback);
}

void BreakScheduler::SetOnWarning(WarningCallback callback, Duration warning_time)
{
  on_warning_ = std::move(callback);
  warning_time_ = warning_time;
}

void BreakScheduler::UpdateConfig(const BreakConfig& short_break, const BreakConfig& long_break,
                                  const OverlayConfig& overlay)
{
  // Determine which timer-relevant settings changed before updating configs.
  const bool short_interval_changed = (short_break.interval != short_config_.interval);
  const bool long_interval_changed = (long_break.interval != long_config_.interval);
  const bool snooze_duration_changed = (overlay.snooze_duration != overlay_config_.snooze_duration);
  const bool short_enabled_changed = (short_break.enabled != short_config_.enabled);
  const bool long_enabled_changed = (long_break.enabled != long_config_.enabled);
  const bool timers_need_reset = short_interval_changed || long_interval_changed;
  // SetMessages starts the rotation over (and reshuffles a random order), so a save that leaves
  // the messages alone must not call it, or every settings change shows the first message again.
  const bool short_messages_changed = (short_break.messages != short_config_.messages);
  const bool long_messages_changed = (long_break.messages != long_config_.messages);

  short_config_ = short_break;
  long_config_ = long_break;
  overlay_config_ = overlay;

  if (short_messages_changed)
  {
    short_messages_->SetMessages(short_break.messages);
  }
  short_messages_->SetRotate(short_break.rotate_messages);
  if (long_messages_changed)
  {
    long_messages_->SetMessages(long_break.messages);
  }
  long_messages_->SetRotate(long_break.rotate_messages);

  if (timers_need_reset)
  {
    // Interval durations changed: recreate the interval timers from scratch.
    // An active break keeps running. The state machine and the overlays leave
    // it only through OnBreakEnd, so clearing break_active_ here would leave
    // the app in BreakActive. The break's end starts the new interval timers.
    const bool was_running = is_running_;

    is_running_ = false;
    warning_sent_ = false;

    short_interval_total_ = short_break.interval;
    long_interval_total_ = long_break.interval;

    short_timer_ = std::make_unique<Timer>(short_break.interval);
    long_timer_ = std::make_unique<Timer>(long_break.interval);
    snooze_timer_ = std::make_unique<Timer>(overlay.snooze_duration);
    if (!break_active_)
    {
      active_break_type_ = BreakType::kShort;
      break_timer_ = std::make_unique<Timer>(Duration::zero());
      break_timer_->SetOnExpired([this]() { CompleteBreak(); });
    }

    short_timer_->SetOnExpired([this]() { OnIntervalOver(BreakType::kShort); });

    long_timer_->SetOnExpired([this]() { OnIntervalOver(BreakType::kLong); });

    snooze_timer_->SetOnExpired([this]() { TriggerBreak(active_break_type_); });

    is_running_ = was_running;
    if (was_running && !break_active_)
    {
      if (short_config_.enabled)
      {
        short_timer_->Start();
      }
      if (long_config_.enabled)
      {
        long_timer_->Start();
      }
    }

    spdlog::info(
        "BreakScheduler timers reset due to interval change: "
        "short[interval={}s] long[interval={}s]{}",
        short_break.interval.count(), long_break.interval.count(),
        break_active_ ? "; the active break continues" : "");
  }
  else if (snooze_duration_changed)
  {
    // Only snooze duration changed: recreate the snooze timer without
    // disturbing the running short/long break timers.
    snooze_timer_ = std::make_unique<Timer>(overlay.snooze_duration);
    snooze_timer_->SetOnExpired([this]() { TriggerBreak(active_break_type_); });

    spdlog::debug("Snooze timer updated to {}s", overlay.snooze_duration.count());
  }

  if (!timers_need_reset && (short_enabled_changed || long_enabled_changed))
  {
    const bool can_start_timers = is_running_ && !break_active_ && !snooze_timer_->IsRunning();

    if (short_enabled_changed)
    {
      if (short_config_.enabled)
      {
        short_timer_->Reset();
        short_interval_total_ = short_config_.interval;
        if (can_start_timers)
        {
          short_timer_->Start();
        }
      }
      else
      {
        short_timer_->Pause();
      }
    }

    if (long_enabled_changed)
    {
      if (long_config_.enabled)
      {
        long_timer_->Reset();
        long_interval_total_ = long_config_.interval;
        if (can_start_timers)
        {
          long_timer_->Start();
        }
      }
      else
      {
        long_timer_->Pause();
      }
    }
  }

  spdlog::info(
      "BreakScheduler configuration updated: short[enabled={}, interval={}s, duration={}s, "
      "messages={}, rotate={}] "
      "long[enabled={}, interval={}s, duration={}s, messages={}, rotate={}]",
      short_break.enabled, short_break.interval.count(), short_break.duration.count(),
      short_break.messages.size(), short_break.rotate_messages, long_break.enabled,
      long_break.interval.count(), long_break.duration.count(), long_break.messages.size(),
      long_break.rotate_messages);
}

void BreakScheduler::OnIntervalOver(BreakType type)
{
  const BreakConfig& config = type == BreakType::kShort ? short_config_ : long_config_;
  if (break_active_ || !config.enabled)
  {
    return;
  }
  if (is_holding_)
  {
    // Its timer stays at zero, which is how GetHeldBreak() knows.
    spdlog::info("{} break held back", BreakTypeToString(type));
    return;
  }
  TriggerBreak(type);
}

void BreakScheduler::TriggerBreak(BreakType type)
{
  break_active_ = true;
  active_break_type_ = type;
  warning_sent_ = false;

  const BreakConfig& config = type == BreakType::kShort ? short_config_ : long_config_;
  MessageProvider& messages = type == BreakType::kShort ? *short_messages_ : *long_messages_;

  break_timer_ = std::make_unique<Timer>(config.duration);
  break_timer_->SetOnExpired([this]() { CompleteBreak(); });
  break_timer_->Start();

  BreakInfo info{.type = type,
                 .duration = config.duration,
                 .message = messages.GetNext(),
                 .can_skip = overlay_config_.allow_skip,
                 .can_snooze = overlay_config_.allow_snooze,
                 .snooze_duration = overlay_config_.snooze_duration};

  const auto short_remaining = short_config_.enabled ? short_timer_->GetRemaining().count() : -1;
  const auto long_remaining = long_config_.enabled ? long_timer_->GetRemaining().count() : -1;

  spdlog::info("{} break triggered: '{}' (duration={}s, short_remaining={}s, long_remaining={}s)",
               BreakTypeToString(type), info.message, config.duration.count(), short_remaining,
               long_remaining);

  if (on_break_start_)
  {
    on_break_start_(info);
  }
}

void BreakScheduler::CheckWarnings()
{
  if (!on_warning_ || is_holding_ || warning_sent_ || warning_time_ == Duration::zero())
  {
    return;
  }

  auto time_until = GetTimeUntilNextBreak();
  if (!time_until)
  {
    return;
  }

  if (*time_until <= warning_time_)
  {
    warning_sent_ = true;
    on_warning_(GetNextBreakType(), *time_until);
    spdlog::debug("Warning sent: {} break in {}s", BreakTypeToString(GetNextBreakType()),
                  time_until->count());
  }
}

}  // namespace blinkbreak
