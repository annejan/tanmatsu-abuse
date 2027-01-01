// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the badge's input code gives the game after a time in which the game
// did not look, as at the start or while a level loads. A press that is over is
// forgotten after a second; a key or a button that is still down counts.
// And what the triggers of a Stadia controller press: each its own button only.
//   abhost_stall        about 16 seconds

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "ab_input.h"
#include "ab_pad.h"
#include "bsp/input.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "usb_sim.h"

static uint32_t start;
static bool     failed;

uint32_t abp_ticks_ms(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)(now.tv_sec * 1000 + now.tv_nsec / 1000000) - start;
}

const char* abp_save_dir(void) { return "/dev/null/"; }  // no usb.txt
int         ab_volume(void) { return -1; }
void        abp_volume_step(int percent) { (void)percent; }

static void key(uint32_t scancode) {
    static QueueHandle_t queue;
    bsp_input_get_queue(&queue);
    bsp_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.type                   = INPUT_EVENT_TYPE_SCANCODE;
    event.args_scancode.scancode = scancode;
    xQueueSend(queue, &event, 0);
}

// Waits until `ms`, and then looks at once at all that waits.
static void look(uint32_t ms, const char* name, const char* wanted) {
    char        got[400] = "";
    abp_event_t ev;
    while (abp_ticks_ms() < ms) {
        usleep(1000);
    }
    while (ab_input_poll(&ev)) {
        const char* const what = ev.type == ABP_KEY_DOWN      ? "key"
                                 : ev.type == ABP_BUTTON_DOWN ? "button"
                                 : ev.type == ABP_BUTTON_UP   ? "button up"
                                                              : NULL;
        if (what != NULL) {  // the game leaves the release of a key alone that it does not know
            snprintf(got + strlen(got), sizeof(got) - strlen(got), "%s %u.", what, (unsigned)ev.code);
        }
    }
    const bool ok = strcmp(got, wanted) == 0;
    printf("%s  %s: '%s'%s%s\n", ok ? "ok    " : "FAILED", name, got, ok ? "" : ", not ", ok ? "" : wanted);
    failed |= !ok;
}

// What the gamepad has down at `ms`.
static void pad(uint32_t ms, const char* name, uint32_t wanted) {
    abp_pad_t got = {0};
    while (abp_ticks_ms() < ms) {
        ab_input_pad(&got);
        usleep(10000);
    }
    const bool ok = got.buttons == wanted;
    printf("%s  %s: %#x%s\n", ok ? "ok    " : "FAILED", name, (unsigned)got.buttons, ok ? "" : ", not its button");
    failed |= !ok;
}

int main(void) {
    char  name[] = "/tmp/abhost_stall_XXXXXX";
    FILE* f      = fdopen(mkstemp(name), "w");
    fputs("4000 plug mouse\n5000 mouse 0 1\n6000 mouse 1 0\n8200 mouse 0 0\n"
          "8300 mouse 1 0\n8350 mouse 0 0\n10700 mouse 1 0\n10750 mouse 0 0\n"
          "14400 plug stadia\n15000 pad 256\n15400 pad 0\n15600 pad 512\n", f);
    fclose(f);
    start = abp_ticks_ms();
    usb_sim_start(name, abp_ticks_ms);
    remove(name);
    abp_input_page(false, 1000);
    look(5500, "nothing", "");
    look(8000, "a button down for 2 s", "button 1.");
    look(10500, "let go, and a click 2 s ago", "button up 1.");
    look(11000, "a click just now", "button 1.button up 1.");
    key(BSP_INPUT_SCANCODE_ENTER);
    key(BSP_INPUT_SCANCODE_ENTER | BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
    look(12500, "a key pressed 1.5 s ago", "");
    key(BSP_INPUT_SCANCODE_W);
    look(14000, "a key down for 1.5 s", "key 26.");
    key(BSP_INPUT_SCANCODE_ENTER);
    key(BSP_INPUT_SCANCODE_ENTER | BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
    look(14200, "a key just now", "key 40.");
    pad(15300, "Stadia, the left trigger", ABP_PAD_LT);
    pad(15550, "Stadia, no trigger", 0);
    pad(15900, "Stadia, the right trigger", ABP_PAD_RT);
    puts(failed ? "FAILED" : "all ok");
    return failed;
}
