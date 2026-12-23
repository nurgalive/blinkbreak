// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file slint_test_backend.cpp
/// @brief Implementation of the headless Slint helpers for tests.

#include "slint_test_backend.hpp"

#include <slint-platform.h>
#include <slint-testing.h>
#include <slint.h>

#include <mutex>

#include <gtest/gtest.h>

#include "ui/ui_thread.hpp"

#ifndef SLINT_FEATURE_TESTING
  #error "The app tests need Slint built with SLINT_FEATURE_TESTING (the default)."
#endif

namespace blinkbreak::testing
{

void InitSlintTestBackend()
{
  static std::once_flag once;
  std::call_once(once,
                 []
                 {
                   // slint::testing::init() calls this, but its header also requires
                   // SLINT_FEATURE_EXPERIMENTAL, and turning that on rebuilds Slint. The
                   // function is exported whenever SLINT_FEATURE_TESTING is on.
                   slint::cbindgen_private::slint_testing_init_backend();
                 });
}

void PumpSlintEvents()
{
  // Each pass runs every task queued before its quit request. A task can post another one
  // behind that request, so repeat until PostToUiThread() has nothing left in flight.
  constexpr int kMaxPasses = 1000;
  for (int pass = 0; pass < kMaxPasses && PendingUiTaskCount() > 0; ++pass)
  {
    slint::invoke_from_event_loop([] { slint::quit_event_loop(); });
    slint::run_event_loop(slint::EventLoopMode::RunUntilQuit);
  }
  // The testing backend leaves this out. Slint puts off some work for each new window until then,
  // and keeps a little memory for it.
  slint::platform::update_timers_and_animations();
  if (PendingUiTaskCount() > 0)
  {
    ADD_FAILURE() << PendingUiTaskCount() << " UI tasks still pending after " << kMaxPasses
                  << " event loop passes";
  }
}

}  // namespace blinkbreak::testing
