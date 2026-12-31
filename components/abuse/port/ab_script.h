// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Input from a file, for a run with nobody at the keys: on a PC (host/) and
// on the badge (/sd/abuse/script.txt, in every build). From tanmatsu-fodder.
//
// A line is "<milliseconds since the start> <what>":
//   key <SDL scancode>   down, and up 60 ms later (41 Esc, 40 Enter, 44 space,
//                        79 right, 80 left, 81 down, 82 up)
//   down <SDL scancode>  a key goes down and stays down
//   up <SDL scancode>
//   move <dx> <dy>       the mouse, in counts
//   mdown <button>       1 left, 2 middle, 3 right
//   mup <button>
//   pad <buttons>        the gamepad's buttons (ABP_PAD_*), until the next line;
//                        several lines at one time are quick taps
//   lstick <x> <y>       its sticks, -32767 to 32767, down is positive
//   rstick <x> <y>
//   wheel <steps>        up is positive
//   volume <percent>     as the volume keys: 5 or -5
//   shot                 keep the next picture
//   quit                 as the power button
//   end                  stop the program
//   hang                 stop the game for good, for a test of the stall detector:
//                        30 s later the badge is back at the launcher, with the
//                        report in crash.txt
// Lines that start with # are comments. The times must not go back.

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ab_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

// False when there is no such file or it has no lines.
bool ab_script_load(const char* path);
// The next event that is due. "shot", "end", "pad" and the
// sticks are kept for the calls below.
bool ab_script_poll(uint32_t now_ms, abp_event_t* ev);
bool ab_script_take_shot(void);
bool ab_script_ended(void);
// Adds the script's gamepad to a real one.
void ab_script_pad(abp_pad_t* pad);

#ifdef __cplusplus
}
#endif
