# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# Test executable - Unit tests
add_executable(blinkbreak_tests
    unit/test_timer.cpp
    unit/test_state_machine.cpp
    unit/test_config_manager.cpp
    unit/test_settings_form.cpp
    unit/test_message_list.cpp
    unit/test_message_provider.cpp
    unit/test_break_scheduler.cpp
    unit/test_break_timeline.cpp
    unit/test_app_id.cpp
    unit/test_command_line.cpp
    unit/test_logging.cpp
    unit/test_build_info.cpp
    unit/test_atomic_file.cpp
    unit/test_usage_history.cpp
    unit/test_usage_report.cpp
    unit/test_local_time.cpp
    unit/test_saved_state.cpp
)

target_link_libraries(blinkbreak_tests
    PRIVATE
        blinkbreak_core
        GTest::gtest
        GTest::gtest_main
        GTest::gmock
)

if(NOT BLINKBREAK_CORE_ONLY)
    target_sources(blinkbreak_tests
        PRIVATE
            unit/test_monitor_manager.cpp
            unit/test_idle_detector.cpp
            unit/test_notification.cpp
            unit/test_dnd_detector.cpp
            unit/test_call_detector.cpp
            unit/test_tray_icon.cpp
            unit/test_single_instance.cpp
            unit/test_launch_at_login.cpp
            unit/test_url_opener.cpp
            unit/test_sound_player.cpp
            # The tray icons and the sounds are resources of the executable that uses them.
            $<$<BOOL:${WIN32}>:${PROJECT_SOURCE_DIR}/resources/blinkbreak.rc>
    )
    target_link_libraries(blinkbreak_tests PRIVATE blinkbreak_platform)
endif()

target_include_directories(blinkbreak_tests
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/support
)

target_compile_definitions(blinkbreak_tests
    PRIVATE
        BLINKBREAK_RESOURCES_DIR="${PROJECT_SOURCE_DIR}/resources"
)

if(WIN32)
    # The shortcut tests write .lnk files with IShellLinkW; the launch-at-login tests use the
    # registry.
    target_link_libraries(blinkbreak_tests PRIVATE advapi32 ole32 shell32)
endif()

blinkbreak_copy_runtime_dlls(blinkbreak_tests)

# Register tests with CTest
gtest_discover_tests(blinkbreak_tests DISCOVERY_TIMEOUT 30 DISCOVERY_MODE PRE_TEST)

if(BLINKBREAK_CORE_ONLY)
    return()
endif()

# Support library for the tests that run AppController, OverlayManager and
# TrayManager. It compiles the blinkbreak_ui sources again instead of linking
# blinkbreak_ui, because debug presets build blinkbreak_ui with Slint live
# preview, which reloads the .slint files at run time. The generated headers
# keep the app's namespaces, which the UI sources name.
add_library(blinkbreak_app_test_support STATIC
    ${PROJECT_SOURCE_DIR}/src/ui/app_controller.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/overlay_manager.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/slint_generated_odr_guard.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/tray_manager.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/ui_thread.cpp
    support/slint_test_backend.cpp
    support/slint_test_backend.hpp
    support/test_harness.cpp
    support/test_harness.hpp
    support/mock_platform.hpp
)

target_include_directories(blinkbreak_app_test_support
    PUBLIC
        ${PROJECT_SOURCE_DIR}/src
        ${PROJECT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/support
)

target_link_libraries(blinkbreak_app_test_support
    PUBLIC
        blinkbreak_core
        blinkbreak_platform
        Slint::Slint
        GTest::gtest
        GTest::gmock
)

target_compile_definitions(blinkbreak_app_test_support
    PUBLIC
        _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
)
target_compile_options(blinkbreak_app_test_support
    PUBLIC
        /wd4624
)

slint_target_sources(blinkbreak_app_test_support
    ${PROJECT_SOURCE_DIR}/ui/main_window.slint
    NAMESPACE blinkbreak_main_window_ui
)
slint_target_sources(blinkbreak_app_test_support
    ${PROJECT_SOURCE_DIR}/ui/overlay.slint
    NAMESPACE blinkbreak_overlay_ui
)

# Integration tests: the real AppController with mock platform services
add_executable(blinkbreak_integration_tests
    integration/test_full_workflow.cpp
    integration/test_idle_integration.cpp
    integration/test_dnd_integration.cpp
    integration/test_call_integration.cpp
    integration/test_config_changes.cpp
    integration/test_extended_simulation.cpp
)

target_link_libraries(blinkbreak_integration_tests
    PRIVATE
        blinkbreak_app_test_support
        GTest::gtest_main
)

blinkbreak_copy_runtime_dlls(blinkbreak_integration_tests)

# Register integration tests with CTest
gtest_discover_tests(blinkbreak_integration_tests
    DISCOVERY_TIMEOUT 60
    DISCOVERY_MODE PRE_TEST
    TEST_PREFIX "integration_"
)

# App tests: AppController, OverlayManager and TrayManager on their own
add_executable(blinkbreak_app_tests
    app/test_app_controller.cpp
    app/test_overlay_manager.cpp
    app/test_tray_manager.cpp
)

target_link_libraries(blinkbreak_app_tests
    PRIVATE
        blinkbreak_app_test_support
        GTest::gtest_main
)

blinkbreak_copy_runtime_dlls(blinkbreak_app_tests)

gtest_discover_tests(blinkbreak_app_tests
    DISCOVERY_TIMEOUT 60
    DISCOVERY_MODE PRE_TEST
    TEST_PREFIX "app_"
)

# Performance tests
add_executable(blinkbreak_performance_tests
    performance/test_memory.cpp
    performance/test_cpu.cpp
    performance/test_startup.cpp
)

target_link_libraries(blinkbreak_performance_tests
    PRIVATE
        blinkbreak_app_test_support
        GTest::gtest_main
)

# Link Windows-specific libraries for memory profiling
if(WIN32)
    target_link_libraries(blinkbreak_performance_tests PRIVATE psapi)
endif()

blinkbreak_copy_runtime_dlls(blinkbreak_performance_tests)

# Register performance tests with CTest
gtest_discover_tests(blinkbreak_performance_tests
    DISCOVERY_TIMEOUT 120
    DISCOVERY_MODE PRE_TEST
    TEST_PREFIX "perf_"
)

# UI tests subdirectory
add_subdirectory(ui)
