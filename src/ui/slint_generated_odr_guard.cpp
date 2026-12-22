// SPDX-FileCopyrightText: 2026 nurgalive
// SPDX-License-Identifier: GPL-3.0-only

/// @file slint_generated_odr_guard.cpp
/// @brief Compile-time guard against name collisions between Slint-generated headers.
///
/// Every `.slint` file compiled into `blinkbreak_ui` produces its own header and
/// translation unit. Since Slint 1.19 each generated header defines helper
/// classes such as `SharedGlobals` whose contents differ per file. Without a
/// distinct `NAMESPACE` per `slint_target_sources()` call those classes share
/// one name, the linker merges their inline members (an ODR violation), and the
/// break overlay crashes at runtime with an access violation.
///
/// Including all generated headers of the target in a single translation unit
/// turns any such collision into a compile error (C2011 "type redefinition")
/// instead of silent memory corruption. Add new generated headers here.

#include "main_window.h"
#include "overlay.h"
