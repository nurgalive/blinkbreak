# SPDX-FileCopyrightText: 2026 nurgalive
# SPDX-License-Identifier: GPL-3.0-only

# Install rules and the portable ZIP: cmake --build --preset=release, then
# cpack --preset=release. The ZIP lands in build/release/package.
#
# The dependencies bring install rules of their own (headers, .lib files), so
# everything of ours is in the component "app", and only that is packaged.
#
# The MSVC runtime DLLs must stay out of the package. The GPL lets a program use
# them as system libraries, but only while they are not distributed with it:
# https://www.gnu.org/licenses/gpl-faq.html#WindowsRuntimeAndGPL

set(_component app)

install(TARGETS blinkbreak RUNTIME DESTINATION . COMPONENT ${_component})
install(FILES $<TARGET_RUNTIME_DLLS:blinkbreak> DESTINATION . COMPONENT ${_component})

# The GPL asks for directions to the source code next to the program. Each
# library is named with the tag that was built.
find_package(Git REQUIRED)
set(BLINKBREAK_LIBRARY_SOURCES "")
foreach(_library IN ITEMS
        "slint;https://github.com/slint-ui/slint"
        "glaze;https://github.com/stephenberry/glaze"
        "spdlog;https://github.com/gabime/spdlog"
        "wintoast;https://github.com/mohabouje/WinToast")
    list(GET _library 0 _name)
    list(GET _library 1 _url)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --exact-match
        WORKING_DIRECTORY "${${_name}_SOURCE_DIR}"
        OUTPUT_VARIABLE _tag
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    string(APPEND BLINKBREAK_LIBRARY_SOURCES "${_url}/tree/${_tag}\n")
endforeach()
configure_file(${CMAKE_CURRENT_LIST_DIR}/package_readme.txt.in
    ${CMAKE_BINARY_DIR}/generated/package/README.txt @ONLY NEWLINE_STYLE CRLF)
# Windows line endings, whatever the checkout has.
foreach(_file IN ITEMS LICENSE THIRD-PARTY-NOTICES.txt)
    configure_file(${PROJECT_SOURCE_DIR}/${_file}
        ${CMAKE_BINARY_DIR}/generated/package/${_file} @ONLY NEWLINE_STYLE CRLF)
endforeach()
install(FILES
    ${CMAKE_BINARY_DIR}/generated/package/README.txt
    ${CMAKE_BINARY_DIR}/generated/package/LICENSE
    ${CMAKE_BINARY_DIR}/generated/package/THIRD-PARTY-NOTICES.txt
    DESTINATION . COMPONENT ${_component})

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME BlinkBreak)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_FILE_NAME "BlinkBreak-${PROJECT_VERSION}-win64")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/package")
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};BlinkBreak;${_component};/")
include(CPack)
