# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

cmake_minimum_required(VERSION 3.31)

cmake_policy(SET CMP0048 NEW)

project(BlinkBreak
    VERSION 0.1.0
    DESCRIPTION "Eye strain prevention application"
    LANGUAGES CXX
)

# Set C++23 standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile commands for IDE support
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Options
option(BLINKBREAK_BUILD_TESTS "Build unit tests" ON)
option(BLINKBREAK_BUILD_DOCS "Build documentation" OFF)
option(BLINKBREAK_ENABLE_COVERAGE "Instrument blinkbreak_core for a coverage report (clang-cl)" OFF)
option(BLINKBREAK_ENABLE_SANITIZERS "Build with ASan and UBSan (clang-cl, see the asan preset)" OFF)
option(BLINKBREAK_CORE_ONLY "Build only blinkbreak_core and its tests, which also run on Linux" OFF)

include(${PROJECT_SOURCE_DIR}/cmake/BlinkBreakSanitizers.cmake)

# Include FetchContent for dependencies
include(FetchContent)

# GoogleTest, glaze, spdlog and WinToast are built as static libraries, so the
# app ships no DLL for them. A normal (non-cache) variable does this: it
# shadows a BUILD_SHARED_LIBS cache entry, such as the ON that Slint's
# option(BUILD_SHARED_LIBS) writes, and it is unset again before Slint.
# Test targets must not define GTEST_LINKED_AS_SHARED_LIBRARY: it declares the
# gtest API dllimport, and the linker then reports LNK4217/LNK4286 for every
# gtest symbol.
set(BUILD_SHARED_LIBS OFF)

# Fetch Google Test
if(BLINKBREAK_BUILD_TESTS)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.18.0
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    enable_testing()
    include(GoogleTest)
endif()

# Fetch glaze
FetchContent_Declare(
    glaze
    GIT_REPOSITORY https://github.com/stephenberry/glaze.git
    GIT_TAG v9.1.0
)
FetchContent_MakeAvailable(glaze)

# Fetch spdlog
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.17.0
)
# Without wide file names spdlog opens its log file through the ANSI code page,
# which cannot name a user folder with other characters. A normal variable, like
# BUILD_SHARED_LIBS above, overrides spdlog's option() and its cached OFF.
if(WIN32)
    set(SPDLOG_WCHAR_FILENAMES ON)
endif()
FetchContent_MakeAvailable(spdlog)
target_compile_definitions(spdlog PRIVATE _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)

# Everything but the core needs Windows and Slint.
if(NOT BLINKBREAK_CORE_ONLY)

# Fetch WinToast
FetchContent_Declare(
    wintoast
    GIT_REPOSITORY https://github.com/mohabouje/WinToast.git
    GIT_TAG v1.3.2
)
FetchContent_MakeAvailable(wintoast)

if(NOT TARGET WinToast::WinToast)
    if(TARGET WinToast)
        add_library(WinToast::WinToast ALIAS WinToast)
    else()
        add_library(WinToast INTERFACE)
        add_library(WinToast::WinToast ALIAS WinToast)
        target_include_directories(WinToast INTERFACE
            ${wintoast_SOURCE_DIR}/src
        )
        target_sources(WinToast INTERFACE
            ${wintoast_SOURCE_DIR}/src/wintoastlib.cpp
        )
    endif()
endif()

# Slint stays a shared library (slint_cpp.dll), its default.
unset(BUILD_SHARED_LIBS)

# Fetch Slint
FetchContent_Declare(
    slint
    GIT_REPOSITORY https://github.com/slint-ui/slint.git
    GIT_TAG v1.19.1
    SOURCE_SUBDIR api/cpp
)
FetchContent_MakeAvailable(slint)

endif()

include(${PROJECT_SOURCE_DIR}/cmake/BlinkBreakRuntimeDlls.cmake)
include(${PROJECT_SOURCE_DIR}/cmake/BlinkBreakCoverage.cmake)

# Add subdirectories
add_subdirectory(src)

if(WIN32 AND NOT BLINKBREAK_CORE_ONLY)
    include(${PROJECT_SOURCE_DIR}/cmake/BlinkBreakPackaging.cmake)
endif()

if(BLINKBREAK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
