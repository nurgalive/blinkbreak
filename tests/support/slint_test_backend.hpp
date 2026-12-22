// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file slint_test_backend.hpp
/// @brief Runs Slint headless for tests that drive AppController and its managers.

#ifndef BLINKBREAK_TESTS_SUPPORT_SLINT_TEST_BACKEND_HPP
#define BLINKBREAK_TESTS_SUPPORT_SLINT_TEST_BACKEND_HPP

namespace blinkbreak::testing
{

/// @brief Installs Slint's testing backend, once per process.
///
/// Windows created afterwards never appear on screen, and the event loop is a plain queue
/// that PumpSlintEvents() drains. Call it before anything else touches Slint.
void InitSlintTestBackend();

/// @brief Runs every task posted with slint::invoke_from_event_loop, including the tasks
///        those tasks post, on the calling thread.
void PumpSlintEvents();

}  // namespace blinkbreak::testing

#endif  // BLINKBREAK_TESTS_SUPPORT_SLINT_TEST_BACKEND_HPP
