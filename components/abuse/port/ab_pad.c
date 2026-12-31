// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#include "ab_pad.h"

// Set and read by the game's task only.
static bool     one_by_one;
static uint32_t keep_ms = 1000;
static unsigned page;

void abp_input_page(bool each, uint32_t keep) {
    if (each != one_by_one) {
        page++;
    }
    one_by_one = each;
    keep_ms    = keep;
}

bool ab_input_old(uint32_t ms) {
    return abp_ticks_ms() - ms > keep_ms;
}

bool ab_pad_put(ab_pad_list_t* list, uint32_t ms, uint32_t buttons, int16_t lx, int16_t ly) {
    const unsigned at = atomic_load_explicit(&list->put, memory_order_relaxed);
    if (at - atomic_load_explicit(&list->taken, memory_order_acquire) == AB_PAD_WAITING) {
        return false;
    }
    list->wait[at % AB_PAD_WAITING] = (ab_pad_change_t){buttons, lx, ly, ms};
    atomic_store_explicit(&list->put, at + 1, memory_order_release);
    return true;
}

void ab_pad_take(ab_pad_list_t* list, abp_pad_t* out) {
    // The keys have another meaning since the last look: what was pressed
    // before that is forgotten, what is still down counts.
    const bool forget = list->page != page;
    list->page        = page;

    uint32_t       seen = 0;
    unsigned       at   = atomic_load_explicit(&list->taken, memory_order_relaxed);
    const unsigned put  = atomic_load_explicit(&list->put, memory_order_acquire);
    while (at != put) {
        list->now = list->wait[at++ % AB_PAD_WAITING];
        if (forget || ab_input_old(list->now.ms)) {
            continue;
        }
        if (one_by_one) {
            break;
        }
        // In play everything since the last look at once: a queue of old
        // steps would make the game lag behind the hands.
        seen |= list->now.buttons;
    }
    atomic_store_explicit(&list->taken, at, memory_order_release);
    out->buttons = list->now.buttons | seen;
    if (one_by_one) {
        out->lx = list->now.lx;
        out->ly = list->now.ly;
    }
}
