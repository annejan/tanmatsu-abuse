// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Input on the badge: its keyboard, and a USB keyboard, mouse and gamepad.
// From tanmatsu-fodder's of_input.c.
//
// Each key keeps its own name here; ab_event.cpp gives them their meaning.
// The volume keys change the speaker's volume;
// the power button leaves.

#include "ab_input.h"

#include <stdatomic.h>
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/input.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "ab_pad.h"
#include "tpk_audio.h"
#include "usb_mouse.h"

typedef struct {
    uint16_t pc;
    uint8_t  key;
} key_map_t;

// PC set 1 (BSP) to SDL scancode.
static const key_map_t key_map[] = {
    {BSP_INPUT_SCANCODE_ESC, 41},
    {BSP_INPUT_SCANCODE_ENTER, 40},
    {BSP_INPUT_SCANCODE_ESCAPED_KPENTER, 88},
    {BSP_INPUT_SCANCODE_BACKSPACE, 42},
    {BSP_INPUT_SCANCODE_TAB, 43},
    {BSP_INPUT_SCANCODE_SPACE, 44},
    {BSP_INPUT_SCANCODE_1, 30},
    {BSP_INPUT_SCANCODE_2, 31},
    {BSP_INPUT_SCANCODE_3, 32},
    {BSP_INPUT_SCANCODE_4, 33},
    {BSP_INPUT_SCANCODE_5, 34},
    {BSP_INPUT_SCANCODE_6, 35},
    {BSP_INPUT_SCANCODE_7, 36},
    {BSP_INPUT_SCANCODE_8, 37},
    {BSP_INPUT_SCANCODE_9, 38},
    {BSP_INPUT_SCANCODE_0, 39},
    {BSP_INPUT_SCANCODE_A, 4},
    {BSP_INPUT_SCANCODE_B, 5},
    {BSP_INPUT_SCANCODE_C, 6},
    {BSP_INPUT_SCANCODE_D, 7},
    {BSP_INPUT_SCANCODE_E, 8},
    {BSP_INPUT_SCANCODE_F, 9},
    {BSP_INPUT_SCANCODE_G, 10},
    {BSP_INPUT_SCANCODE_H, 11},
    {BSP_INPUT_SCANCODE_I, 12},
    {BSP_INPUT_SCANCODE_J, 13},
    {BSP_INPUT_SCANCODE_K, 14},
    {BSP_INPUT_SCANCODE_L, 15},
    {BSP_INPUT_SCANCODE_M, 16},
    {BSP_INPUT_SCANCODE_N, 17},
    {BSP_INPUT_SCANCODE_O, 18},
    {BSP_INPUT_SCANCODE_P, 19},
    {BSP_INPUT_SCANCODE_Q, 20},
    {BSP_INPUT_SCANCODE_R, 21},
    {BSP_INPUT_SCANCODE_S, 22},
    {BSP_INPUT_SCANCODE_T, 23},
    {BSP_INPUT_SCANCODE_U, 24},
    {BSP_INPUT_SCANCODE_V, 25},
    {BSP_INPUT_SCANCODE_W, 26},
    {BSP_INPUT_SCANCODE_X, 27},
    {BSP_INPUT_SCANCODE_Y, 28},
    {BSP_INPUT_SCANCODE_Z, 29},
    {BSP_INPUT_SCANCODE_MINUS, 45},
    {BSP_INPUT_SCANCODE_EQUAL, 46},
    {BSP_INPUT_SCANCODE_LEFTBRACE, 47},
    {BSP_INPUT_SCANCODE_RIGHTBRACE, 48},
    {BSP_INPUT_SCANCODE_BACKSLASH, 49},
    {BSP_INPUT_SCANCODE_SEMICOLON, 51},
    {BSP_INPUT_SCANCODE_APOSTROPHE, 52},
    {BSP_INPUT_SCANCODE_GRAVE, 53},
    {BSP_INPUT_SCANCODE_COMMA, 54},
    {BSP_INPUT_SCANCODE_DOT, 55},
    {BSP_INPUT_SCANCODE_SLASH, 56},
    {BSP_INPUT_SCANCODE_CAPSLOCK, 57},
    {BSP_INPUT_SCANCODE_F1, 58},
    {BSP_INPUT_SCANCODE_F2, 59},
    {BSP_INPUT_SCANCODE_F3, 60},
    {BSP_INPUT_SCANCODE_F4, 61},
    {BSP_INPUT_SCANCODE_F5, 62},
    {BSP_INPUT_SCANCODE_F6, 63},
    {BSP_INPUT_SCANCODE_F7, 64},
    {BSP_INPUT_SCANCODE_F8, 65},
    {BSP_INPUT_SCANCODE_F9, 66},
    {BSP_INPUT_SCANCODE_F10, 67},
    {BSP_INPUT_SCANCODE_F11, 68},
    {BSP_INPUT_SCANCODE_F12, 69},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_INSERT, 73},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME, 74},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP, 75},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL, 76},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_END, 77},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN, 78},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT, 79},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT, 80},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN, 81},
    {BSP_INPUT_SCANCODE_ESCAPED_GREY_UP, 82},
    {BSP_INPUT_SCANCODE_LEFTCTRL, 224},
    {BSP_INPUT_SCANCODE_LEFTSHIFT, 225},
    {BSP_INPUT_SCANCODE_LEFTALT, 226},
    {BSP_INPUT_SCANCODE_ESCAPED_RCTRL, 228},
    {BSP_INPUT_SCANCODE_RIGHTSHIFT, 229},
    {BSP_INPUT_SCANCODE_ESCAPED_RALT, 230},
};

// The game's event queue

#define QUEUE_SIZE 128
static abp_event_t queue[QUEUE_SIZE];
static int         queue_head, queue_count;

static void push(abp_event_type_t type, uint32_t code, int dx, int dy) {
    if (queue_count < QUEUE_SIZE) {
        queue[(queue_head + queue_count) % QUEUE_SIZE] = (abp_event_t){type, code, dx, dy};
        queue_count++;
    }
}

// One step of the mouse, with at most eight events. False: there was none.
static bool poll_mouse(void) {
    static const uint8_t number[3] = {1, 3, 2};  // left, right, middle
    static uint8_t       was;                    // as the game knows them
    static uint8_t       down;                   // as they are
    usb_mouse_step_t     step;
    if (!usb_mouse_poll(&step)) {
        // The press was too old, but the button is still down: that counts, as
        // with the gamepad. A shot must not need a second press after a stall.
        for (int b = 0; b < 3; b++) {
            if (down & ~was & (1 << b)) {
                push(ABP_BUTTON_DOWN, number[b], 0, 0);
            }
        }
        was |= down;
        return false;
    }
    down = step.buttons;
    if (step.dx != 0 || step.dy != 0) {
        push(ABP_MOVE, 0, step.dx, step.dy);
    }
    // A click that is too old for the page on the screen is none, but what the
    // game thinks is down must still come up.
    const bool old = ab_input_old(step.ms);
    if (step.wheel != 0 && !old) {
        push(ABP_WHEEL, 0, 0, step.wheel);
    }
    for (int b = 0; b < 3; b++) {
        const uint8_t bit = (uint8_t)(1 << b);
        if (step.pressed & bit && !old) {
            if (was & bit) {
                push(ABP_BUTTON_UP, number[b], 0, 0);
            }
            push(ABP_BUTTON_DOWN, number[b], 0, 0);
            was |= bit;
        }
        if (was & bit && !(step.buttons & bit)) {
            push(ABP_BUTTON_UP, number[b], 0, 0);
            was &= (uint8_t)~bit;
        }
    }
    return true;
}

typedef struct {
    uint32_t code;  // the BSP's scancode
    uint32_t ms;    // when
} waiting_key_t;

// Keys that went down too long ago for the page on the screen. One that came up
// again too is forgotten; one that is still down counts (late_keys()).
static bool late[256];

static void handle_scancode(waiting_key_t event) {
    const bool     pressed = (event.code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
    const uint32_t code    = event.code & ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
    for (size_t i = 0; i < sizeof(key_map) / sizeof(key_map[0]); i++) {
        if (key_map[i].pc == code) {
            const uint8_t key = key_map[i].key;
            late[key]         = pressed && ab_input_old(event.ms);
            if (!late[key]) {
                push(pressed ? ABP_KEY_DOWN : ABP_KEY_UP, key, 0, 0);
            }
            return;
        }
    }
}

// After the last event that waited.
static void late_keys(void) {
    for (int key = 0; key < 256; key++) {
        if (late[key]) {
            late[key] = false;
            push(ABP_KEY_DOWN, (uint32_t)key, 0, 0);
        }
    }
}

// The gamepad. A task samples it every 10 ms: the game looks once in a frame
// (67 ms), and in a menu not while it draws or loads. No tap may be lost.

// A trigger counts as pulled past 100 of 255.
#define TRIGGER 100

// How far the left stick must go to count as a tap in a menu, of 32767
// (DEAD_ZONE in ab_event.cpp).
#define STICK 9000

static atomic_int    pad_axis[4];  // lx, ly, rx, ry at the last sample
static ab_pad_list_t pad_list;

static int side(int v) {
    return v <= -STICK ? -1 : v >= STICK ? 1 : 0;
}

static void sample_pad(const badge_hid_state_t* st) {
    static uint32_t sent;
    static int      sent_x, sent_y;
    uint32_t        b       = 0;
    int             axis[4] = {0};
    // Not st->device_connected: that goes when any USB device goes, also the
    // mouse next to a pad that stays. gamepad_seen is the pad's own.
    if (st->gamepad_seen) {
        const gamepad_report_t* g = &st->gamepad;
        if (!g->valid) {
            return;
        }
        b |= g->buttons.a ? ABP_PAD_A : 0;
        b |= g->buttons.b ? ABP_PAD_B : 0;
        b |= g->buttons.x ? ABP_PAD_X : 0;
        b |= g->buttons.y ? ABP_PAD_Y : 0;
        b |= g->buttons.start ? ABP_PAD_START : 0;
        b |= g->buttons.select ? ABP_PAD_BACK : 0;
        b |= g->buttons.l1 ? ABP_PAD_LB : 0;
        b |= g->buttons.r1 ? ABP_PAD_RB : 0;
        b |= (g->buttons.l2 || g->lt > TRIGGER) ? ABP_PAD_LT : 0;
        b |= (g->buttons.r2 || g->rt > TRIGGER) ? ABP_PAD_RT : 0;
        b |= g->dpad_up ? ABP_PAD_UP : 0;
        b |= g->dpad_down ? ABP_PAD_DOWN : 0;
        b |= g->dpad_left ? ABP_PAD_LEFT : 0;
        b |= g->dpad_right ? ABP_PAD_RIGHT : 0;
        const int from[4] = {g->lx, g->ly, g->rx, g->ry};
        for (int i = 0; i < 4; i++) {
            const int v = (from[i] - 128) * 258;
            axis[i]     = v < -32767 ? -32767 : v;
        }
    }
    for (int i = 0; i < 4; i++) {
        atomic_store(&pad_axis[i], axis[i]);
    }
    // With a full list the next sample tries again: a button never stays down.
    const int x = side(axis[0]), y = side(axis[1]);
    if ((b != sent || x != sent_x || y != sent_y) && 
        ab_pad_put(&pad_list, abp_ticks_ms(), b, (int16_t)axis[0], (int16_t)axis[1])) {
        sent   = b;
        sent_x = x;
        sent_y = y;
    }
}

void ab_input_pad(abp_pad_t* out) {
    out->lx = (int16_t)atomic_load(&pad_axis[0]);
    out->ly = (int16_t)atomic_load(&pad_axis[1]);
    out->rx = (int16_t)atomic_load(&pad_axis[2]);
    out->ry = (int16_t)atomic_load(&pad_axis[3]);
    ab_pad_take(&pad_list, out);
}

// The kit gives each change of a gamepad and each click of a mouse only to one
// caller of badge_hid_look(): this one looks for both.
static void sample_usb(void) {
    badge_hid_state_t st;
    badge_hid_look(&st);
    sample_pad(&st);
    usb_mouse_sample(&st);
}

// The BSP's input queue has 32 places, and what does not fit is lost. A
// task takes the events from it at once into a queue with more room.
static QueueHandle_t bsp_queue, game_queue;
static TaskHandle_t  drain_handle;

static void drain_task(void* arg) {
    (void)arg;
    bsp_input_event_t event;
    for (;;) {
        if (xQueueReceive(bsp_queue, &event, pdMS_TO_TICKS(10)) == pdTRUE) {
            // The power button here and not in ab_input_poll(): a game that
            // loads or hangs does not get there.
            if (event.type == INPUT_EVENT_TYPE_ACTION) {
                if (event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event.args_action.state) {
                    ab_tanmatsu_leave();
                } else if (event.args_action.type == BSP_INPUT_ACTION_TYPE_AUDIO_JACK && ab_volume() < 0) {
                    // The launcher has a volume for headphones and one for the speaker.
                    tpk_audio_set_volume(tpk_audio_launcher_volume());
                }
            } else if (event.type == INPUT_EVENT_TYPE_SCANCODE) {
                const waiting_key_t key = {event.args_scancode.scancode, abp_ticks_ms()};
                xQueueSend(game_queue, &key, 0);
            } else if (event.type == INPUT_EVENT_TYPE_NAVIGATION && event.args_navigation.state) {
                const int step = event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP     ? 5
                                 : event.args_navigation.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN ? -5
                                                                                                     : 0;
                if (step != 0) {
                    abp_volume_step(step);
                }
            }
        }
        sample_usb();
    }
}

void ab_input_start(void) {
    if (bsp_input_get_queue(&bsp_queue) != ESP_OK || bsp_queue == NULL) {
        return;
    }
    game_queue = xQueueCreate(128, sizeof(waiting_key_t));
    if (game_queue == NULL ||
        xTaskCreatePinnedToCore(drain_task, "ab-input", 4096, NULL, 6, &drain_handle, 1) != pdPASS) {
        ESP_LOGE("ab-input", "Could not start the input task");
    }
}

void ab_input_stop(void) {
    if (drain_handle != NULL && drain_handle != xTaskGetCurrentTaskHandle()) {
        vTaskDelete(drain_handle);
        drain_handle = NULL;
    }
}

bool ab_input_poll(abp_event_t* ev) {
    if (queue_count == 0) {
        waiting_key_t key;
        while (game_queue != NULL && queue_count < QUEUE_SIZE - 16) {
            if (xQueueReceive(game_queue, &key, 0) != pdTRUE) {
                late_keys();
                break;
            }
            handle_scancode(key);
        }
        while (queue_count < QUEUE_SIZE - 16 && poll_mouse()) {
        }
    }
    if (queue_count == 0) {
        return false;
    }
    *ev        = queue[queue_head];
    queue_head = (queue_head + 1) % QUEUE_SIZE;
    queue_count--;
    return true;
}
