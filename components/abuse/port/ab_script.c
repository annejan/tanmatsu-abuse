// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#include "ab_script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ab_pad.h"

typedef struct {
    uint32_t ms;
    char     what[8];
    int      a, b;
} line_t;

static line_t*  lines;
static size_t   count, next;
static bool     shot, ended;
static abp_pad_t pad;       // as the last line left it
static ab_pad_list_t taps;  // and each line on the way there
static uint32_t release_key, release_at;

bool ab_script_load(const char* path) {
    FILE* f = fopen(path, "r");
    if (f == NULL) {
        return false;
    }
    char   text[160];
    size_t room = 0;
    while (fgets(text, sizeof(text), f) != NULL) {
        line_t   l  = {0};
        unsigned ms = 0;
        if (text[0] == '#' || sscanf(text, "%u %7s %d %d", &ms, l.what, &l.a, &l.b) < 2) {
            continue;
        }
        l.ms = ms;
        if (count == room) {
            room         = room ? room * 2 : 64;
            line_t* more = realloc(lines, room * sizeof(*lines));
            if (more == NULL) {
                break;
            }
            lines = more;
        }
        lines[count++] = l;
    }
    fclose(f);
    return count > 0;
}

bool ab_script_poll(uint32_t now_ms, abp_event_t* ev) {
    if (release_key != 0 && (int32_t)(now_ms - release_at) >= 0) {
        *ev         = (abp_event_t){ABP_KEY_UP, release_key, 0, 0};
        release_key = 0;
        return true;
    }
    while (release_key == 0 && next < count && lines[next].ms <= now_ms) {
        const line_t* l = &lines[next++];
        if (strcmp(l->what, "key") == 0) {
            *ev         = (abp_event_t){ABP_KEY_DOWN, (uint32_t)l->a, 0, 0};
            release_key = (uint32_t)l->a;
            release_at  = now_ms + 60;
            return true;
        } else if (strcmp(l->what, "down") == 0) {
            *ev = (abp_event_t){ABP_KEY_DOWN, (uint32_t)l->a, 0, 0};
            return true;
        } else if (strcmp(l->what, "up") == 0) {
            *ev = (abp_event_t){ABP_KEY_UP, (uint32_t)l->a, 0, 0};
            return true;
        } else if (strcmp(l->what, "move") == 0) {
            *ev = (abp_event_t){ABP_MOVE, 0, l->a, l->b};
            return true;
        } else if (strcmp(l->what, "mdown") == 0) {
            *ev = (abp_event_t){ABP_BUTTON_DOWN, (uint32_t)l->a, 0, 0};
            return true;
        } else if (strcmp(l->what, "mup") == 0) {
            *ev = (abp_event_t){ABP_BUTTON_UP, (uint32_t)l->a, 0, 0};
            return true;
        } else if (strcmp(l->what, "wheel") == 0) {
            *ev = (abp_event_t){ABP_WHEEL, 0, 0, l->a};
            return true;
        } else if (strcmp(l->what, "quit") == 0) {
            *ev = (abp_event_t){ABP_QUIT, 0, 0, 0};
            return true;
        } else if (strcmp(l->what, "pad") == 0) {
            pad.buttons = (uint32_t)l->a;
            ab_pad_put(&taps, l->ms, pad.buttons, pad.lx, pad.ly);
        } else if (strcmp(l->what, "lstick") == 0) {
            pad.lx = (int16_t)l->a;
            pad.ly = (int16_t)l->b;
            ab_pad_put(&taps, l->ms, pad.buttons, pad.lx, pad.ly);
        } else if (strcmp(l->what, "rstick") == 0) {
            pad.rx = (int16_t)l->a;
            pad.ry = (int16_t)l->b;
        } else if (strcmp(l->what, "volume") == 0) {
            abp_volume_step(l->a);
        } else if (strcmp(l->what, "shot") == 0) {
            shot = true;
        } else if (strcmp(l->what, "hang") == 0) {
            abp_hang();
        } else if (strcmp(l->what, "end") == 0) {
            ended = true;
        }
    }
    return false;
}

bool ab_script_take_shot(void) {
    const bool s = shot;
    shot         = false;
    return s;
}

bool ab_script_ended(void) {
    return ended;
}

void ab_script_pad(abp_pad_t* out) {
    abp_pad_t now = pad;
    ab_pad_take(&taps, &now);
    out->buttons |= now.buttons;
    if (now.lx != 0 || now.ly != 0) {
        out->lx = now.lx;
        out->ly = now.ly;
    }
    if (pad.rx != 0 || pad.ry != 0) {
        out->rx = pad.rx;
        out->ry = pad.ry;
    }
}
