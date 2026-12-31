# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The port on a PC, without a window: the same engine and platform files as
# on the badge, with a script for the input (host_platform.c).
#   cmake -S host -B build-host && make -C build-host
#   build-host/abhost <data folder> <output folder> <seconds> [script] -- [the engine's options]

cmake_minimum_required(VERSION 3.24)
project(abhost C CXX)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
option(SANITIZE "Address and undefined behaviour sanitizers" OFF)
# As on the badge: char is unsigned on RISC-V. The engine's files get
# -fsigned-char after this, there and here (sources.cmake).
add_compile_options(-funsigned-char)
option(UNSIGNED_ENGINE "The engine with an unsigned char too: to see what depends on it" OFF)
option(M32 "A 32 bit program, for the heap" OFF)

include(${CMAKE_CURRENT_LIST_DIR}/../components/abuse/sources.cmake)
if(UNSIGNED_ENGINE)
    list(REMOVE_ITEM AB_ENGINE_OPTIONS -fsigned-char)
endif()
ab_make_changed_sources(${CMAKE_BINARY_DIR}/changed)

find_package(Threads REQUIRED)
if(SANITIZE)
    add_compile_options(-fsanitize=address,undefined)
    add_link_options(-fsanitize=address,undefined)
endif()
if(M32)
    add_compile_options(-m32)
    add_link_options(-m32)
endif()
set(OPL ${CMAKE_CURRENT_LIST_DIR}/../components/opl)
set(ALL_SRCS ${AB_SRCS} ${AB_CHANGED_SRCS} ${AB_ENGINE_PORT_SRCS} ${AB_PORT_SRCS} host_platform.c
    ${OPL}/opl_chip.cpp ${OPL}/opl_midi.c ${OPL}/midi_file.c
    ${OPL}/ymfm/src/ymfm_opl.cpp ${OPL}/ymfm/src/ymfm_adpcm.cpp ${OPL}/ymfm/src/ymfm_pcm.cpp)
set_property(SOURCE ${AB_SRCS} ${AB_CHANGED_SRCS} ${AB_ENGINE_PORT_SRCS} APPEND PROPERTY COMPILE_OPTIONS ${AB_ENGINE_OPTIONS})
# As on the badge: SDL's clock (ours), not Linux'.
set_property(SOURCE ${AB_SRC}/lol/timer.cpp APPEND PROPERTY COMPILE_OPTIONS -U__linux__)
set_property(SOURCE ${CMAKE_BINARY_DIR}/changed/game.cpp APPEND PROPERTY COMPILE_DEFINITIONS main=abuse_main)
set_property(SOURCE ${AB_PORT_SRCS} host_platform.c APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra)

add_executable(abhost ${ALL_SRCS})
target_include_directories(abhost PRIVATE ${AB_INCS} ${OPL}/include ${OPL}/ymfm/src)
target_link_libraries(abhost PRIVATE Threads::Threads m)
option(WORDS "memcpy() and memset() in words, for counting instructions" OFF)
if(WORDS)
    target_sources(abhost PRIVATE words.c)
    target_link_options(abhost PRIVATE -Wl,--wrap=memcpy,--wrap=memset)
endif()
option(HEAP "Count the heap (heap.c)" OFF)
if(HEAP)
    target_sources(abhost PRIVATE heap.c)
    target_compile_definitions(abhost PRIVATE ABHOST_HEAP)
    target_link_options(abhost PRIVATE -static-libstdc++
        -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup)
endif()

# The same, with the badge's own USB input code above a USB driver that is not
# real (usb_sim.c). It needs managed_components: build for the badge once.
set(ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
set(HID ${ROOT}/managed_components/badgeteam__hid-host)
set(KIT_HID ${ROOT}/port-kit/components/tpk_badge_hid)
if(EXISTS ${HID}/src/hid_layout.c AND NOT M32)
    set(USB_SRCS usb_sim.c ${AB_BASE}/port/ab_input.c ${AB_BASE}/port/usb_mouse.c
        ${KIT_HID}/src/badge_hid_host.c ${KIT_HID}/src/badge_hid_drivers.c ${HID}/src/hid_layout.c ${HID}/src/hid_gamepad.c)
    add_executable(abhost_usb ${ALL_SRCS} ${USB_SRCS})
    target_include_directories(abhost_usb PRIVATE ${AB_INCS} ${OPL}/include ${OPL}/ymfm/src stubs ${KIT_HID}/include
        ${HID}/include ${HID}/test_native ${ROOT}/managed_components/badgeteam__badge-bsp
        ${ROOT}/managed_components/espressif__usb_host_hid/include)
    target_compile_definitions(abhost_usb PRIVATE ABHOST_USB BADGE_HID_NO_NAVIGATION)
    # hid-host's test folder has an esp_log.h too: ours goes first.
    target_link_libraries(abhost_usb PRIVATE Threads::Threads m)
    # The input code alone, after a time in which the game did not look.
    add_executable(abhost_stall test_stall.c ${USB_SRCS} ${AB_BASE}/port/ab_pad.c)
    foreach(property INCLUDE_DIRECTORIES COMPILE_DEFINITIONS)
        set_property(TARGET abhost_stall PROPERTY ${property} $<TARGET_PROPERTY:abhost_usb,${property}>)
    endforeach()
    target_link_libraries(abhost_stall PRIVATE Threads::Threads m)
endif()
