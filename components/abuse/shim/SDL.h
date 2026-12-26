// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The little of SDL that the engine itself calls (lol/timer.cpp).
#pragma once
#include <stdint.h>
#include "ab_platform.h"
typedef uint32_t Uint32;
#define SDL_INIT_TIMER 0
static inline int    SDL_Init(Uint32) { return 0; }
static inline Uint32 SDL_GetTicks(void) { return abp_ticks_ms(); }
static inline void   SDL_Delay(Uint32 ms) { abp_delay_ms(ms); }
