# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# UI test executable(s)
add_executable(blinkbreak_ui_tests
    test_main_window.cpp
    test_settings_dialog.cpp
    test_timer_display.cpp
    test_overlay.cpp
    ui_test_backend.cpp
)

target_link_libraries(blinkbreak_ui_tests
    PRIVATE
        Slint::Slint
        GTest::gtest
        GTest::gtest_main
        GTest::gmock
)

target_include_directories(blinkbreak_ui_tests
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src
)

target_compile_definitions(blinkbreak_ui_tests
    PRIVATE
        _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
)
target_compile_options(blinkbreak_ui_tests
    PRIVATE
        /wd4624
)

blinkbreak_copy_runtime_dlls(blinkbreak_ui_tests)

slint_target_sources(blinkbreak_ui_tests
    ${PROJECT_SOURCE_DIR}/ui/main_window.slint
    NAMESPACE ui_test_main_window
)
slint_target_sources(blinkbreak_ui_tests
    ${PROJECT_SOURCE_DIR}/ui/overlay.slint
    NAMESPACE ui_test_overlay
)
slint_target_sources(blinkbreak_ui_tests
    ${PROJECT_SOURCE_DIR}/ui/components/timer_display.slint
    NAMESPACE ui_test_timer_display
)

gtest_discover_tests(blinkbreak_ui_tests
    DISCOVERY_TIMEOUT 30
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS ui
    TEST_PREFIX "ui_"
)
