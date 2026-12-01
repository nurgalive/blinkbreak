# Platform library
add_subdirectory(platform)

# Core library
if(NOT TARGET blinkbreak_core)
    add_library(blinkbreak_core STATIC)
    target_sources(blinkbreak_core
        PRIVATE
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
            core/settings_form.cpp
            core/settings_form.hpp
            core/command_line.cpp
            core/command_line.hpp
            core/logging.cpp
            core/logging.hpp
    )
    target_include_directories(blinkbreak_core
        PUBLIC
            ${PROJECT_SOURCE_DIR}/include
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_link_libraries(blinkbreak_core
        PUBLIC
            glaze::glaze
            spdlog::spdlog
    )
    target_compile_definitions(blinkbreak_core
        PRIVATE
            _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
    )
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
# Icon conversion: SVG -> ICO (multi-resolution)
# ---------------------------------------------------------------------------
set(ICON_SCRIPT "${PROJECT_SOURCE_DIR}/scripts/convert_icons.py")
set(ICON_SVG_BLUE   "${PROJECT_SOURCE_DIR}/resources/bb_logo_notext.svg")
set(ICON_SVG_YELLOW "${PROJECT_SOURCE_DIR}/resources/bb_logo_notext_yellow.svg")
set(ICON_ICO_BLUE   "${PROJECT_SOURCE_DIR}/resources/bb_logo_blue.ico")
set(ICON_ICO_YELLOW "${PROJECT_SOURCE_DIR}/resources/bb_logo_yellow.ico")

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_custom_command(
    OUTPUT  ${ICON_ICO_BLUE} ${ICON_ICO_YELLOW}
    COMMAND ${Python3_EXECUTABLE} ${ICON_SCRIPT}
            ${ICON_SVG_BLUE}   ${ICON_ICO_BLUE}
            ${ICON_SVG_YELLOW} ${ICON_ICO_YELLOW}
    DEPENDS ${ICON_SVG_BLUE} ${ICON_SVG_YELLOW} ${ICON_SCRIPT}
    COMMENT "Converting SVG icons to ICO (16/32/48/256)"
    VERBATIM
)

add_custom_target(blinkbreak_icons DEPENDS ${ICON_ICO_BLUE} ${ICON_ICO_YELLOW})

# ---------------------------------------------------------------------------
# Windows resource file (.rc) — embeds the ICO files into the executable
# ---------------------------------------------------------------------------
if(WIN32)
    set(BLINKBREAK_RC "${PROJECT_SOURCE_DIR}/resources/blinkbreak.rc")
endif()

# Main executable
if(NOT TARGET blinkbreak)
    add_executable(blinkbreak
        main.cpp
        $<$<BOOL:${WIN32}>:${BLINKBREAK_RC}>
    )
    add_dependencies(blinkbreak blinkbreak_icons)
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
