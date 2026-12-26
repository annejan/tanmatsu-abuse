// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#pragma once

#include "ab_platform.h"

void ab_input_start(void);
void ab_input_stop(void);
bool ab_input_poll(abp_event_t* ev);
void ab_input_pad(abp_pad_t* out);

// The power button (ab_tanmatsu.c).
void ab_tanmatsu_leave(void);  // the game quits, or is ended after 3 s
