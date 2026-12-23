# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# Platform-specific implementations

add_library(blinkbreak_platform STATIC)

target_sources(blinkbreak_platform
    PRIVATE
        platform_interface.hpp
        null_tray_icon.cpp
        url_opener.cpp
)

# Add Windows-specific sources if on Windows
if(WIN32)
    target_sources(blinkbreak_platform
        PRIVATE
            windows/tray_icon_win.hpp
            windows/tray_icon_win.cpp
            windows/monitor_manager_win.hpp
            windows/monitor_manager_win.cpp
            windows/idle_detector_win.hpp
            windows/idle_detector_win.cpp
            windows/notification_win.hpp
            windows/notification_win.cpp
            windows/dnd_detector_win.hpp
            windows/dnd_detector_win.cpp
            windows/call_detector_win.hpp
            windows/call_detector_win.cpp
            windows/single_instance_win.hpp
            windows/single_instance_win.cpp
            windows/launch_at_login_win.hpp
            windows/launch_at_login_win.cpp
            windows/url_opener_win.hpp
            windows/url_opener_win.cpp
            windows/sound_player_win.hpp
            windows/sound_player_win.cpp
    )
endif()

target_include_directories(blinkbreak_platform
    PUBLIC
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/resources
)

target_link_libraries(blinkbreak_platform
    PUBLIC
        spdlog::spdlog
)

# Link Windows-specific libraries
if(WIN32)
    target_link_libraries(blinkbreak_platform
        PRIVATE
            advapi32
            shell32
            winmm
            ole32
            Shcore
            WinToast::WinToast
            runtimeobject
            wtsapi32
    )
endif()

target_compile_definitions(blinkbreak_platform
    PRIVATE
        _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING
)

target_compile_features(blinkbreak_platform PUBLIC cxx_std_23)
