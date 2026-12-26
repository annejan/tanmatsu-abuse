# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Abuse as an ESP-IDF component. sources.cmake lists what is built of the
# unchanged upstream (abuse/, a submodule).

include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)
set(changed ${CMAKE_CURRENT_BINARY_DIR}/changed)
if(CMAKE_BUILD_EARLY_EXPANSION)
    # ESP-IDF reads this file twice; the first pass must make nothing.
    set(AB_CHANGED_SRCS)
else()
    ab_make_changed_sources(${changed})
endif()

idf_component_register(
    SRCS ${AB_SRCS} ${AB_CHANGED_SRCS} ${AB_ENGINE_PORT_SRCS} ${AB_PORT_SRCS}
         port/ab_input.c port/ab_tanmatsu.c port/usb_mouse.c
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS ${AB_INCS}
    PRIV_REQUIRES esp_timer esp_pm badge-bsp opl
                  tpk_display tpk_audio tpk_sdlog tpk_crashlog tpk_badge_hid tpk_profiler tpk_heartbeat
    LDFRAGMENTS linker.lf
)
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()

# Upstream's code is not ours to fix: no warnings for it.
set_property(SOURCE ${AB_SRCS} ${AB_CHANGED_SRCS} ${AB_ENGINE_PORT_SRCS} APPEND PROPERTY COMPILE_OPTIONS ${AB_ENGINE_OPTIONS})
# `double` is software on the P4: constants as float.
set_property(SOURCE ${AB_SRCS} ${AB_CHANGED_SRCS} APPEND PROPERTY COMPILE_OPTIONS -fsingle-precision-constant)
set_property(SOURCE ${changed}/game.cpp APPEND PROPERTY COMPILE_DEFINITIONS main=abuse_main)

if(AB_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE AB_RELEASE=1)
endif()
