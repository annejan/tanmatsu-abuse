// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What a gamepad did, in order, until the game looks. The game looks once in a
// frame (67 ms), and not at all while it draws a page or loads: two quick taps
// must stay two taps for a menu, and what was pressed long ago must not answer
// a question that nobody had seen yet.
//
// One task puts, one takes. ab_input.c has such a list for a real gamepad,
// ab_script.c one for the gamepad of a test.

#pragma once

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include "ab_platform.h"

#define AB_PAD_WAITING 64

typedef struct {
    uint32_t buttons;
    int16_t  lx, ly;
    uint32_t ms;
} ab_pad_change_t;

typedef struct {
    ab_pad_change_t wait[AB_PAD_WAITING];
    atomic_uint     put, taken;
    ab_pad_change_t now;   // what the game knows
    unsigned        page;  // the abp_input_page() of the last look
} ab_pad_list_t;

// ms: when. False: the list is full. Try again later with what is down then.
bool ab_pad_put(ab_pad_list_t* list, uint32_t ms, uint32_t buttons, int16_t lx, int16_t ly);
// Sets the buttons of `out`, as abp_input_page() asked, and in a menu the left
// stick too: its tilts are taps there. In play the stick is what the caller has.
void ab_pad_take(ab_pad_list_t* list, abp_pad_t* out);

// Is a press of that moment too old for the page that the game shows now?
bool ab_input_old(uint32_t ms);
