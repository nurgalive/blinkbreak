# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# Builds everything with AddressSanitizer and UndefinedBehaviorSanitizer when
# BLINKBREAK_ENABLE_SANITIZERS is on, and does nothing otherwise. Include it
# before the dependencies are fetched: the MSVC library lays out std::string and
# std::vector checks differently with ASan, and the linker rejects a mix.
# Slint's DLL is Rust and is not instrumented.
#
# On Windows only clang-cl can do this: MSVC has ASan but no UBSan.
# LeakSanitizer does not exist for Windows. On Linux it is a part of ASan, and
# the linux-core preset uses it.
if(NOT BLINKBREAK_ENABLE_SANITIZERS)
    return()
endif()

set(_blinkbreak_sanitizer_flags -fsanitize=address,undefined -fno-sanitize-recover=undefined)
if(NOT WIN32)
    add_compile_options(${_blinkbreak_sanitizer_flags} -fno-omit-frame-pointer)
    add_link_options(${_blinkbreak_sanitizer_flags})
    return()
endif()

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_BUILD_TYPE STREQUAL "Debug")
    message(FATAL_ERROR
        "BLINKBREAK_ENABLE_SANITIZERS needs clang-cl and the release runtime; "
        "configure with the 'asan' preset.")
endif()

# clang's ASan does not support the debug runtime (/MDd).
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

# CMake runs the linker itself, so it has to name the libraries that clang-cl
# would add.
execute_process(
    COMMAND "${CMAKE_CXX_COMPILER}" /clang:-print-resource-dir
    OUTPUT_VARIABLE _blinkbreak_clang_resource_dir
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)
cmake_path(SET _blinkbreak_clang_libs NORMALIZE "${_blinkbreak_clang_resource_dir}/lib/windows")
# blinkbreak_copy_runtime_dlls() puts it next to every executable.
set(BLINKBREAK_ASAN_DLL "${_blinkbreak_clang_libs}/clang_rt.asan_dynamic-x86_64.dll")

add_compile_options(${_blinkbreak_sanitizer_flags})
add_link_options(
    "/LIBPATH:${_blinkbreak_clang_libs}"
    clang_rt.asan_dynamic-x86_64.lib
    /WHOLEARCHIVE:clang_rt.asan_dynamic_runtime_thunk-x86_64.lib
    /INCREMENTAL:NO
)
