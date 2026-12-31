// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Between the port's own C++ files.
#pragma once
#include <stdint.h>

void ab_count_frame(uint32_t convert_us, uint32_t present_us);

// ab_setup.cpp: the port's settings, saved in settings.txt.
struct ab_settings_t {
    int aim_keys;  // 0: the arrows aim and WASD moves; 1: the other way round
    int larger_view;  // 0: 320x200; 1: 400x240 (the default), at the next start
    int volume;  // ab_volume()
};
extern ab_settings_t ab_settings;
void                 ab_settings_save(void);
