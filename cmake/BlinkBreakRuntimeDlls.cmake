# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# blinkbreak_copy_runtime_dlls(<target>)
#
# Copies the DLLs an executable loads at startup (slint_cpp.dll) next to
# it after every build. Windows looks for them in the executable's directory,
# so without the copy the executable exits with 0xC0000135 (DLL not found),
# and gtest_discover_tests() fails because it runs the test executable.
#
# Every executable target needs this: the Visual Studio and Ninja presets put
# the app, the unit/integration/performance tests and the UI tests in
# different directories.
#
# cmake -E copy_if_different fails without source files, so a target that
# needs no DLLs runs "cmake -E true" instead.
function(blinkbreak_copy_runtime_dlls target)
    if(NOT WIN32)
        return()
    endif()

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E
            $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${target}>>,copy_if_different,true>
            $<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
        COMMAND_EXPAND_LISTS
    )
    if(BLINKBREAK_ENABLE_SANITIZERS)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${BLINKBREAK_ASAN_DLL} $<TARGET_FILE_DIR:${target}>
        )
    endif()
endfunction()
