// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file ui_test_backend.cpp
/// @brief Runs the UI tests on Slint's testing backend.

#include <slint-testing.h>
#include <slint.h>

#include <gtest/gtest.h>

#ifndef SLINT_FEATURE_TESTING
  #error "The UI tests need Slint built with SLINT_FEATURE_TESTING (the default)."
#endif

namespace blinkbreak::ui_test
{
namespace
{

/// Without it, Slint picks the backend of the system. That one creates hidden windows and loads the
/// graphics driver in each test process, which can crash while the process exits.
class TestingBackend : public ::testing::Environment
{
public:
  // slint::testing::init() also needs SLINT_FEATURE_EXPERIMENTAL, which would rebuild Slint.
  void SetUp() override { slint::cbindgen_private::slint_testing_init_backend(); }
};

// GoogleTest owns the environment. gtest_main has no other place to register it.
[[maybe_unused]] const auto* const kTestingBackend =
    ::testing::AddGlobalTestEnvironment(new TestingBackend);

}  // namespace
}  // namespace blinkbreak::ui_test
