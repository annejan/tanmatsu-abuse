// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The picture. The engine draws in 8 bit into main_screen and names the
// parts that changed. This file keeps the picture that is on show, turns it
// into RGB565 with the palette of the moment, and the platform makes it as
// large as the panel.

#include <stdio.h>
#include <string.h>

#include "common.h"

#include "ab_engine.h"
#include "ab_platform.h"
#include "image.h"
#include "palette.h"
#include "video.h"

int    xres, yres;
image* main_screen;

extern palette* lastl;

static uint8_t* shown;  // xres * yres
static uint16_t colours[256];

void set_mode(int, char**) {
    main_screen = new image(ivec2(xres, yres), NULL, 2);
    main_screen->clear();
    shown = (uint8_t*)calloc((size_t)xres, (size_t)yres);
    if (shown == NULL) {
        printf("No memory for the picture\n");
        exit(1);
    }
}

void close_graphics() {
    delete lastl;
    lastl = NULL;
    delete main_screen;
    main_screen = NULL;
    free(shown);
    shown = NULL;
}

// Copies the pixels x1 to x2 - 1 and y1 to y2 - 1 of `im` to (x, y). The
// engine gives x2 and y2 one too small for a whole picture (put_image), and
// a rectangle that goes over the edge for a changed part.
void put_part_image(image* im, int x, int y, int x1, int y1, int x2, int y2) {
    if (shown == NULL) {
        return;
    }
    if (x < 0) {
        x1 -= x;
        x = 0;
    }
    if (y < 0) {
        y1 -= y;
        y = 0;
    }
    const ivec2 size = im->Size();
    if (x2 == size.x - 1) {
        x2 = size.x;
    }
    if (y2 == size.y - 1) {
        y2 = size.y;
    }
    x2 = Min(Min(x2, size.x), x1 + xres - x);
    y2 = Min(Min(y2, size.y), y1 + yres - y);
    if (x1 >= x2) {
        return;
    }
    for (int line = y1; line < y2; line++) {
        memcpy(shown + (size_t)(y + line - y1) * xres + x, im->scan_line(line) + x1, (size_t)(x2 - x1));
    }
}

void palette::load() {
    delete lastl;
    lastl = copy();
    for (int i = 0; i < 256 && i < ncolors; i++) {
        colours[i] = (uint16_t)((red(i) >> 3) << 11 | (green(i) >> 2) << 5 | blue(i) >> 3);
    }
    update_window_done();
}

void palette::load_nice() {
    load();
}

void update_window_done() {
    if (shown == NULL) {
        return;
    }
    const uint32_t start   = abp_micros();
    uint16_t*      picture = abp_picture();
    const uint32_t got     = abp_micros();

    // Two pixels to a word: the picture is in PSRAM.
    const uint8_t* src  = shown;
    uint32_t*      out  = (uint32_t*)(void*)picture;
    const int      size = xres * yres;
    for (int i = 0; i < size; i += 4) {
        const uint32_t a = colours[src[i]] | (uint32_t)colours[src[i + 1]] << 16;
        const uint32_t b = colours[src[i + 2]] | (uint32_t)colours[src[i + 3]] << 16;
        *out++           = a;
        *out++           = b;
    }
    const uint32_t converted = abp_micros();
    // 320x200 was made for a 4:3 monitor. Larger sizes have square pixels.
    abp_present(picture, xres, yres, xres == 320 && yres == 200 ? 1.2f : 1.0f);
    ab_count_frame(converted - got, (got - start) + (abp_micros() - converted));
}
