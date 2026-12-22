# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# blinkbreak_enable_coverage(<library>)
#
# Instruments a static library for LLVM source-based coverage when
# BLINKBREAK_ENABLE_COVERAGE is on, and does nothing otherwise. Every
# executable that links the library then writes a .profraw file when it exits,
# at the path in LLVM_PROFILE_FILE. scripts/run_coverage.ps1 builds, runs and
# reports; use it rather than setting the option by hand.
#
# Only clang-cl can do this: MSVC has no source coverage of its own outside
# Visual Studio Enterprise.
function(blinkbreak_enable_coverage target)
    if(NOT BLINKBREAK_ENABLE_COVERAGE)
        return()
    endif()
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR
            "BLINKBREAK_ENABLE_COVERAGE needs clang-cl; configure with the 'coverage' preset.")
    endif()

    target_compile_options(${target} PRIVATE -fprofile-instr-generate -fcoverage-mapping)

    # clang-cl names clang_rt.profile in the object files, but CMake runs the
    # linker itself, which does not know where clang keeps its libraries.
    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" /clang:-print-resource-dir
        OUTPUT_VARIABLE resource_dir
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    cmake_path(SET resource_dir NORMALIZE "${resource_dir}")
    target_link_directories(${target} INTERFACE "${resource_dir}/lib/windows")
endfunction()
