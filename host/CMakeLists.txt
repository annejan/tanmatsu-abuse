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
option(M32 "A 32 bit program, for the heap" OFF)

include(${CMAKE_CURRENT_LIST_DIR}/../components/abuse/sources.cmake)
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
