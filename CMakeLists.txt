# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.14.0)
project(ps2.resource LANGUAGES C VERSION 1.0)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(CPM-init)

get_verstring(VERSTRING)

if(NOT TARGET devicetree)
    CPMGetPackage(devicetree.resource)
endif()
if(NOT TARGET interrupt)
    CPMGetPackage(interrupt.library)
endif()

# Not on x86ume, where that output waits for ever.
option(PS2_DEBUG "Say on exec's raw serial output what is found" OFF)

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_SOURCE_DIR}/install" CACHE PATH "Install path" FORCE)
endif()

# end.c marks the end of the module and must stay last.
add_executable(ps2.resource
    src/main.c
    src/devicetree.c
    src/controller.c
    src/interrupt.c
    src/events.c
    src/decode.c
    src/end.c
)

if(PS2_DEBUG)
    target_compile_definitions(ps2.resource PRIVATE PS2_DEBUG)
endif()

target_include_directories(ps2.resource PRIVATE include/private)
target_compile_definitions(ps2.resource PRIVATE
    VERSION_STRING="${VERSTRING}"
    LIBRARY_VERSION=${PROJECT_VERSION_MAJOR}
    LIBRARY_REVISION=${PROJECT_VERSION_MINOR}
    LIBRARY_NAME="${PROJECT_NAME}"
)
set_property(TARGET ps2.resource APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds")
# The toolchain provides a 68020 libgcc multilib, also usable by 68040 code.
# Selecting -m68040 at link time falls back to its default 68000 runtime.
target_link_options(ps2.resource PRIVATE -m68020 -nostdlib -nostartfiles -Wall -Wextra -s
    "-Wl,-T${CMAKE_CURRENT_SOURCE_DIR}/ldscript.lds"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/ps2.resource.map")
target_compile_options(ps2.resource PRIVATE -O2 -m68040 -fomit-frame-pointer
    -ffreestanding -fno-builtin -fno-common -Wall -Wextra -Wno-pointer-sign -Werror)

target_link_libraries(ps2.resource PRIVATE devicetree interrupt gcc)
check_rom(ps2.resource ps2.resource)
bin_to_header(ps2.resource)

foreach(program eventlog initmodule)
    add_executable(${program} tests/${program}.c)
    target_compile_options(${program} PRIVATE -O2 -m68020 -noixemul -Wall -Wextra -Wno-pointer-sign -Werror)
    target_link_options(${program} PRIVATE -m68020 -noixemul)
endforeach()

add_project_info(
    "ps2.resource for AmigaOS 3.x"
    "1274906+sidick@users.noreply.github.com (Simon Dick)"
    "driver/input"
    "m68k-amigaos"
)
add_aminet_readme_generator(ps2.resource "ps2.resource.readme")

install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/ps2.resource DESTINATION Devs)
install(FILES README.md LICENSE DESTINATION Documentation/ps2.resource)
