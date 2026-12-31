// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The start: folders, options, key names, and the small parts of the
// platform that the engine asks for (time, a folder's files, a joystick).

#include <atomic>
#include <dirent.h>
#include <string.h>

#include "common.h"

#include "ab_engine.h"
#include "ab_platform.h"
#include "imlib/jdir.h"
#include "imlib/timing.h"
#include "keys.h"
#include "lisp.h"
#include "sdlport/errorui.h"
#include "sdlport/joy.h"
#include "specs.h"
#include "video.h"

void ab_sound_stats(uint32_t* us, uint32_t* worst);

ab_settings_t ab_settings = {0, 1, -1};

static std::atomic<uint32_t> volume_changed;  // when, for ab_volume_save(); 0: not
static std::atomic<bool>     loaded;          // else a save would lose what is in the file

static const char* settings_path(void) {
    static char path[120];
    snprintf(path, sizeof(path), "%ssettings.txt", abp_save_dir());
    return path;
}

void ab_settings_save(void) {
    FILE* f = fopen(settings_path(), "w");
    if (f != NULL) {
        fprintf(f, "aim_keys=%d\nlarger_view=%d\n", ab_settings.aim_keys, ab_settings.larger_view);
        // No line for a volume that the player did not set here: the
        // launcher's counts then, at each start again.
        if (ab_settings.volume >= 0) {
            fprintf(f, "volume=%d\n", ab_settings.volume);
        }
        fclose(f);
    }
}

static void settings_load(void) {
    FILE* f = fopen(settings_path(), "r");
    if (f != NULL) {
        char line[80];
        int  volume;
        while (fgets(line, sizeof(line), f) != NULL) {
            sscanf(line, "aim_keys=%d", &ab_settings.aim_keys);
            sscanf(line, "larger_view=%d", &ab_settings.larger_view);
            // A volume key can be faster than the start of the game.
            if (sscanf(line, "volume=%d", &volume) == 1 && volume >= 0 && volume <= 100 && volume_changed == 0) {
                ab_settings.volume = volume;
            }
        }
        fclose(f);
    }
    loaded = true;
}

extern "C" int ab_volume(void) {
    return ab_settings.volume;
}

extern "C" void ab_volume_set(int percent) {
    ab_settings.volume = percent;
    volume_changed     = abp_ticks_ms() | 1;
}

extern "C" void ab_volume_save(bool now) {
    uint32_t at = volume_changed;
    if (at != 0 && loaded && (now || (int32_t)(abp_ticks_ms() - at) > 1000) &&
        volume_changed.compare_exchange_strong(at, 0)) {
        ab_settings_save();
    }
}

// -view <width> <height>: a larger piece of the level. The engine has -size
// for that, and allows it for the editor only.
void setup(int argc, char** argv) {
    set_filename_prefix(abp_data_dir());
    set_save_filename_prefix(abp_save_dir());
    settings_load();
    xres = ab_settings.larger_view ? 400 : 320;
    yres = ab_settings.larger_view ? 240 : 200;
    for (int i = 1; i + 2 < argc; i++) {
        if (strcmp(argv[i], "-view") == 0) {
            xres = Max(320, Min(atoi(argv[i + 1]), ABP_MAX_W)) & ~3;
            yres = Max(200, Min(atoi(argv[i + 2]), ABP_MAX_H));
        }
    }
    // Without this file the game starts with a question about the darkest
    // grey, meant for the monitors of 1996. 16 changes no colour. The
    // question is still in the main menu.
    char gamma[120];
    snprintf(gamma, sizeof(gamma), "%sgamma.lsp", abp_save_dir());
    if (access(gamma, R_OK) != 0) {
        FILE* f = fopen(gamma, "w");
        if (f != NULL) {
            fprintf(f, "(setq darkest_gray 16)\n");
            fclose(f);
        }
    }
}

// One key for each of the engine's buttons: ab_event.cpp makes these from
// the real keys, the pad and the mouse wheel.
int get_key_binding(char const* dir, int) {
    static const struct {
        char name[8];
        int  key;
    } keys[] = {
        {"left", JK_LEFT}, {"left2", JK_LEFT}, {"right", JK_RIGHT}, {"right2", JK_RIGHT},
        {"up", JK_UP},     {"up2", JK_UP},     {"down", JK_DOWN},   {"down2", JK_DOWN},
        {"b1", JK_CTRL_L}, {"b2", JK_SPACE},   {"b3", JK_CTRL_R},   {"b4", JK_INSERT},
    };
    for (const auto& k : keys) {
        if (strcmp(dir, k.name) == 0) {
            return k.key;
        }
    }
    return 0;
}

// Time

time_marker::time_marker() {
    get_time();
}

void time_marker::get_time() {
    // The end of the game waits in loops of only this call. Give the time
    // away there: the third call in one millisecond is such a loop.
    static uint32_t last;
    static int      calls;
    uint32_t        now = abp_ticks_ms();
    if (now != last) {
        last  = now;
        calls = 0;
    } else if (++calls >= 3) {
        abp_delay_ms(1);
        now   = abp_ticks_ms();
        calls = 0;
    }
    seconds       = (long)(now / 1000);
    micro_seconds = (long)(now % 1000) * 1000;
}

double time_marker::diff_time(time_marker* other) {
    return (double)(seconds - other->seconds) + (double)(micro_seconds - other->micro_seconds) / 1e6;
}

// Files

void get_directory(char* path, char**& files, int& tfiles, char**& dirs, int& tdirs) {
    files = dirs = NULL;
    tfiles = tdirs = 0;
    DIR* d         = opendir(path);
    if (d == NULL) {
        return;
    }
    while (struct dirent* de = readdir(d)) {
        const bool folder = de->d_type == DT_DIR;
        char**&    list   = folder ? dirs : files;
        int&       count  = folder ? tdirs : tfiles;
        list              = (char**)realloc(list, sizeof(char*) * (size_t)(count + 1));
        list[count++]     = strdup(de->d_name);
    }
    closedir(d);
}

// The gamepad is keys and a pointer to the engine (ab_event.cpp).
int joy_init(int, char**) {
    return 0;
}
void joy_status(int& b1, int& b2, int& b3, int& xv, int& yv) {
    b1 = b2 = b3 = xv = yv = 0;
}
void joy_calibrate() {
}

void show_startup_error(const char* format, ...) {
    char    text[200];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    fprintf(stderr, "%s\n", text);
}

void show_error_message(const char* title, const char* format, ...) {
    char    text[200];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    fprintf(stderr, "%s: %s\n", title, text);
}

// Numbers for the heartbeat line

static uint32_t frames, convert_us, present_us;

void ab_count_frame(uint32_t convert, uint32_t present) {
    frames++;
    convert_us += convert;
    present_us += present;
}

extern "C" void abp_take_stats(abp_stats_t* out) {
    out->frames     = frames;
    out->convert_us = convert_us;
    out->present_us = present_us;
    ab_sound_stats(&out->mix_us, &out->mix_worst);
    frames = convert_us = present_us = 0;
}

extern size_t   ab_lisp_peak;  // sources.cmake puts these into lisp.cpp
extern unsigned ab_lisp_collections;

extern "C" void ab_lisp_stats(char* text, size_t size) {
    snprintf(text, size, "Lisp %u of %u KB, temporary at most %u of %u, %u collections",
             (unsigned)(LSpace::Perm.m_free - LSpace::Perm.m_data) / 1024, (unsigned)LSpace::Perm.m_size / 1024,
             (unsigned)ab_lisp_peak, (unsigned)LSpace::Tmp.m_size, ab_lisp_collections);
}
