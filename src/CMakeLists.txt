# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# Platform library
if(NOT BLINKBREAK_CORE_ONLY)
    add_subdirectory(platform)
endif()

# Build date and commit for the About section. The script runs on every build and rewrites the header
# only when its text changes (see cmake/BlinkBreakBuildInfo.cmake).
set(BLINKBREAK_BUILD_INFO_DIR "${CMAKE_BINARY_DIR}/generated")
if(NOT TARGET blinkbreak_build_info)
    add_custom_target(blinkbreak_build_info
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
            -DOUTPUT=${BLINKBREAK_BUILD_INFO_DIR}/build_info_generated.hpp
            -P ${PROJECT_SOURCE_DIR}/cmake/BlinkBreakBuildInfo.cmake
        BYPRODUCTS ${BLINKBREAK_BUILD_INFO_DIR}/build_info_generated.hpp
        COMMENT "Updating the build date and commit"
        VERBATIM
    )
endif()

# Core library
if(NOT TARGET blinkbreak_core)
    add_library(blinkbreak_core STATIC)
    target_sources(blinkbreak_core
        PRIVATE
            core/atomic_file.cpp
            core/atomic_file.hpp
            core/build_info.cpp
            core/build_info.hpp
            core/break_sounds.hpp
            core/local_time.cpp
            core/local_time.hpp
            core/timer.cpp
            core/timer.hpp
            core/state_machine.cpp
            core/state_machine.hpp
            core/config_manager.cpp
            core/config_manager.hpp
            core/config_types.hpp
            core/message_provider.cpp
            core/message_provider.hpp
            core/break_scheduler.cpp
            core/break_scheduler.hpp
            core/break_timeline.cpp
            core/break_timeline.hpp
            core/saved_state.cpp
            core/saved_state.hpp
            core/message_list.cpp
            core/message_list.hpp
            core/settings_form.cpp
            core/settings_form.hpp
            core/command_line.cpp
            core/command_line.hpp
            core/logging.cpp
            core/logging.hpp
            core/usage_history.cpp
            core/usage_history.hpp
            core/usage_report.cpp
            core/usage_report.hpp
    )
    target_include_directories(blinkbreak_core
        PUBLIC
            ${PROJECT_SOURCE_DIR}/include
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
            ${BLINKBREAK_BUILD_INFO_DIR}
    )
    add_dependencies(blinkbreak_core blinkbreak_build_info)
    target_link_libraries(blinkbreak_core
        PUBLIC
            glaze::glaze
            spdlog::spdlog
    )
    target_compile_definitions(blinkbreak_core
        PRIVATE
            _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
    )
    blinkbreak_enable_coverage(blinkbreak_core)
endif()

if(BLINKBREAK_CORE_ONLY)
    return()
endif()

# UI library
if(NOT TARGET blinkbreak_ui)
    add_library(blinkbreak_ui STATIC)
    target_sources(blinkbreak_ui
        PRIVATE
            ui/app_controller.cpp
            ui/app_controller.hpp
            ui/overlay_manager.cpp
            ui/overlay_manager.hpp
            ui/slint_generated_odr_guard.cpp
            ui/tray_manager.cpp
            ui/tray_manager.hpp
            ui/ui_thread.cpp
            ui/ui_thread.hpp
    )
    target_include_directories(blinkbreak_ui
        PUBLIC
            ${PROJECT_SOURCE_DIR}/include
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_link_libraries(blinkbreak_ui
        PUBLIC
            blinkbreak_core
            blinkbreak_platform
            Slint::Slint
    )
    target_compile_definitions(blinkbreak_ui
        PRIVATE
            _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
    )
    target_compile_options(blinkbreak_ui
        PRIVATE
            /wd4624
    )
    # Debug presets build Slint with live preview: SLINT_LIVE_PREVIEW=1 makes
    # slint-compiler emit C++ that reloads the .slint files when they change on
    # disk. slint_target_sources() passes SLINT_COMPILER_ENV_VARS to the
    # compiler. The UI tests in tests/ keep testing the compiled code.
    get_target_property(_blinkbreak_slint_features Slint::Slint SLINT_ENABLED_FEATURES)
    if("LIVE_PREVIEW" IN_LIST _blinkbreak_slint_features)
        list(APPEND SLINT_COMPILER_ENV_VARS SLINT_LIVE_PREVIEW=1)
        message(STATUS "BlinkBreak: Slint live preview enabled for blinkbreak_ui")
    endif()
    # Each generated header needs its own C++ namespace: Slint emits helper
    # classes (e.g. SharedGlobals) with identical names but different layouts
    # per .slint file, and sharing the global namespace is an ODR violation
    # that crashes the break overlay. ui/slint_generated_odr_guard.cpp turns a
    # missing namespace into a compile error.
    slint_target_sources(blinkbreak_ui
        ${PROJECT_SOURCE_DIR}/ui/main_window.slint
        NAMESPACE blinkbreak_main_window_ui
    )
    slint_target_sources(blinkbreak_ui
        ${PROJECT_SOURCE_DIR}/ui/overlay.slint
        NAMESPACE blinkbreak_overlay_ui
    )
endif()

# ---------------------------------------------------------------------------
# Windows resource file (.rc) — embeds the ICO files into the executable
# ---------------------------------------------------------------------------
# The ICO files are tracked in resources/. The build only reads them; it never
# regenerates them, so it writes nothing into the source tree and needs no
# Node.js or Python. Regenerate them from the SVGs by hand with
# scripts/convert_icons.py (see scripts/README.md) and commit the result.
if(WIN32)
    set(BLINKBREAK_RC "${PROJECT_SOURCE_DIR}/resources/blinkbreak.rc")
    file(GLOB BLINKBREAK_SOUNDS CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/sounds/*.wav")
    # rc.exe dependency scanning does not follow ICON and WAVE statements, so
    # recompile the resources when an icon or a sound changes.
    set_source_files_properties(${BLINKBREAK_RC} PROPERTIES
        OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/resources/bb_logo_blue.ico;${PROJECT_SOURCE_DIR}/resources/bb_logo_yellow.ico;${PROJECT_SOURCE_DIR}/resources/sounds.rc;${BLINKBREAK_SOUNDS}"
    )
endif()

# Main executable
if(NOT TARGET blinkbreak)
    add_executable(blinkbreak
        main.cpp
        $<$<BOOL:${WIN32}>:${BLINKBREAK_RC}>
    )
    target_include_directories(blinkbreak
        PRIVATE
            ${PROJECT_SOURCE_DIR}/resources
    )
    target_link_libraries(blinkbreak
        PRIVATE
            blinkbreak_ui
    )
    target_compile_definitions(blinkbreak
        PRIVATE
            _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
    )
    # A GUI app: no console window. MSVC then expects WinMain, so keep main() as the entry point.
    # --version attaches to the parent console in main.cpp.
    set_target_properties(blinkbreak PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC)
        target_link_options(blinkbreak PRIVATE /ENTRY:mainCRTStartup)
    endif()
    blinkbreak_copy_runtime_dlls(blinkbreak)
endif()
