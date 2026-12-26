// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the port's part of the engine (ab_video.cpp, ab_event.cpp,
// ab_sound.cpp, ab_setup.cpp, ab_files.cpp) needs from the machine below it.
// The badge has it in ab_tanmatsu.c, a PC in host/host_platform.c.

#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The largest picture: the panel.
#define ABP_MAX_W 800
#define ABP_MAX_H 480

#define ABP_AUDIO_RATE 44100

typedef enum {
    ABP_NONE = 0,
    ABP_KEY_DOWN,     // code: an SDL scancode (USB HID usage)
    ABP_KEY_UP,
    ABP_MOVE,         // dx, dy: how far the mouse moved
    ABP_BUTTON_DOWN,  // code: 1 left, 2 middle, 3 right
    ABP_BUTTON_UP,
    ABP_WHEEL,        // dy: steps, up is positive
    ABP_QUIT,
} abp_event_type_t;

typedef struct {
    abp_event_type_t type;
    uint32_t         code;
    int              dx, dy;
} abp_event_t;

// The gamepad, buttons by their place on an Xbox pad.
enum {
    ABP_PAD_A     = 1 << 0,
    ABP_PAD_B     = 1 << 1,
    ABP_PAD_X     = 1 << 2,
    ABP_PAD_Y     = 1 << 3,
    ABP_PAD_START = 1 << 4,
    ABP_PAD_BACK  = 1 << 5,
    ABP_PAD_LB    = 1 << 6,
    ABP_PAD_RB    = 1 << 7,
    ABP_PAD_LT    = 1 << 8,
    ABP_PAD_RT    = 1 << 9,
    ABP_PAD_UP    = 1 << 10,
    ABP_PAD_DOWN  = 1 << 11,
    ABP_PAD_LEFT  = 1 << 12,
    ABP_PAD_RIGHT = 1 << 13,
};
typedef struct {
    uint32_t buttons;         // down now, or down for a moment since the last call
    int16_t  lx, ly, rx, ry;  // sticks, -32767 to 32767, down is positive
} abp_pad_t;
void abp_pad(abp_pad_t* out);  // all zero without a pad

// A picture of ABP_MAX_W x ABP_MAX_H RGB565 pixels that nothing reads now.
uint16_t* abp_picture(void);
// Shows the left w pixels and top h lines of it, lines w pixels apart, as
// large as fits. A pixel is `aspect` times as tall as it is wide.
void abp_present(const uint16_t* picture, int w, int h, float aspect);

uint32_t abp_ticks_ms(void);
uint32_t abp_micros(void);
void     abp_delay_ms(uint32_t ms);

bool abp_poll(abp_event_t* ev);

// Fills `frames` stereo frames of signed 16 bit at ABP_AUDIO_RATE.
typedef void (*abp_audio_fill_t)(int16_t* samples, int frames);
bool abp_audio_start(abp_audio_fill_t fill);
void abp_audio_stop(void);
void abp_audio_lock(void);
void abp_audio_unlock(void);

// A line of the engine's, for the log. `error`: it went to stderr.
void abp_log(bool error, const char* line);

// The folders of the game's files and of its saves, both with a / at the end.
const char* abp_data_dir(void);
const char* abp_save_dir(void);

// Memory for whole files, where reads from the card are fast; its end; and how
// much there is.
void*  abp_large_alloc(size_t size);
void   abp_large_release(void* data);
size_t abp_large_free(void);
// Runs `work` once beside the game, after everything that is urgent.
bool   abp_background(void (*work)(void));

// ab_files.cpp: reads the game's files into memory, in the background. Once.
void ab_files_keep(void);
// Asks it to stop. True: it has.
bool ab_files_stop(void);
// How many files the engine opened since the last call.
void ab_files_stats(unsigned* card, unsigned* memory);

// The end of the program. status 0 is a normal end. `why` is the last line
// the engine wrote.
void abp_exit(int status, const char* why) __attribute__((noreturn));

// For the heartbeat line. A call takes the numbers and sets them to zero.
typedef struct {
    uint32_t frames;      // pictures presented
    uint32_t convert_us;  // 8 bit to RGB565
    uint32_t present_us;  // in abp_picture() and abp_present()
    uint32_t mix_us;      // in the sound callback
    uint32_t mix_worst;   // the longest one
} abp_stats_t;
void abp_take_stats(abp_stats_t* out);
// The sizes of the engine's Lisp memory, as text.
void ab_lisp_stats(char* text, size_t size);

// The engine's main() (game.cpp).
int abuse_main(int argc, char* argv[]);

#ifdef __cplusplus
}
#endif
