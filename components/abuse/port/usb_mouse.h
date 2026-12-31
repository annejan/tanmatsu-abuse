// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// (Relicensed from GPL-3.0-or-later to MIT by its author for this port.)

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "badge_hid_host.h"

#ifdef __cplusplus
extern "C" {
#endif

// Start the USB host for a mouse, keyboard or gamepad in the USB-A port.
// Returns at once: the host starts a few seconds later, on a task of its own.
void usb_mouse_start(void);

// Before a restart: no more writing to usb.txt.
void usb_mouse_stop_report(void);

// What the mouse did in one step. Bit 0 is the left button, bit 1 the right and
// bit 2 the middle.
typedef struct {
    int      dx, dy, wheel;
    uint32_t ms;       // when
    uint8_t  buttons;  // down at the end of it
    uint8_t  pressed;  // went down in it: a short click is only here
} usb_mouse_step_t;

// On the input task, with what badge_hid_look() gave.
void usb_mouse_sample(const badge_hid_state_t* state);
// On the game's task: the next step that waits. False: there is none.
bool usb_mouse_poll(usb_mouse_step_t* step);

#ifdef __cplusplus
}
#endif
