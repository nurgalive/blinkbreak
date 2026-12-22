// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file ui_thread.hpp
/// @brief Posts work to the Slint event loop (the UI thread).

#ifndef BLINKBREAK_UI_UI_THREAD_HPP
#define BLINKBREAK_UI_UI_THREAD_HPP

#include <functional>

namespace blinkbreak
{

/// @brief Runs @p task on the UI thread, from the Slint event loop. Safe to call from any thread.
///
/// Wraps slint::invoke_from_event_loop and counts the task until it has run, so tests can
/// drain the event loop (see PendingUiTaskCount()).
void PostToUiThread(std::function<void()> task);

/// @brief Gets the number of tasks posted with PostToUiThread() that have not run yet.
[[nodiscard]] int PendingUiTaskCount();

}  // namespace blinkbreak

#endif  // BLINKBREAK_UI_UI_THREAD_HPP
