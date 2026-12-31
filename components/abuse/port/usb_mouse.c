// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// (Relicensed from GPL-3.0-or-later to MIT by its author for this port.)
//
// USB mouse support through badge_hid (from konsool-HID). badge_hid keeps a
// running total of how far the mouse moved and which buttons are down; the
// input task (ab_input.c) makes steps of that, and the game takes them. USB keyboards go straight into the BSP's
// input queue, like the built-in one.
//
// The release build has no log, so the task that starts the USB host stays
// and writes what is in the port to usb.txt, next to the saves: at each
// change, at most two times a second.

#include "usb_mouse.h"

#include <stdio.h>
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "ab_platform.h"
#include "usb/usb_host.h"

static char const TAG[] = "usb_mouse";

static volatile bool stopping;
static QueueHandle_t steps;

// What the input task saw last, for usb.txt. A second reader of badge_hid's own
// state would take presses away from badge_hid_look().
static badge_hid_state_t latest;
static portMUX_TYPE      latest_lock = portMUX_INITIALIZER_UNLOCKED;

#define REPORT_LINES 60  // enough for a play session, and the file stays small

// A line in usb.txt. The first one of a run starts the file again.
static void report(const char* line) {
    static int lines;
    char       path[96];
    if (lines >= REPORT_LINES || stopping) {
        return;
    }
    snprintf(path, sizeof(path), "%susb.txt", abp_save_dir());
    FILE* f = fopen(path, lines++ == 0 ? "w" : "a");
    if (f != NULL) {
        fprintf(f, "%u ms: %s\n", (unsigned)abp_ticks_ms(), line);
        fclose(f);
    }
}

// What is in the port, in one line.
static void describe(char* line, size_t size) {
    usb_host_lib_info_t info = {0};
    badge_hid_state_t   s;
    usb_host_lib_info(&info);
    taskENTER_CRITICAL(&latest_lock);
    s = latest;
    taskEXIT_CRITICAL(&latest_lock);
    const char* what = info.num_devices == 0 ? "nothing"
                       : s.gamepad_seen      ? "a gamepad that sends reports"
                       : !s.device_connected ? "no HID device seen (an Xbox pad in XInput mode is not one)"
                                             : "no report of a gamepad yet";
    snprintf(line, size, "USB devices: %d; %s; mouse %s; last HID device %04X:%04X \"%s\" (%s)", info.num_devices, what,
             s.mouse_seen ? "yes" : "no", s.vid, s.pid, s.product, s.protocol);
}

static void usb_mouse_task(void* arg) {
    (void)arg;

    // Let the game get through its start before the USB host claims its share.
    vTaskDelay(pdMS_TO_TICKS(3000));

    esp_err_t err = bsp_power_set_usb_host_boost_enabled(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "USB host power failed: %s", esp_err_to_name(err));
        report("the USB port got no power");
        vTaskDelete(NULL);
        return;
    }

    QueueHandle_t input_queue = NULL;
    bsp_input_get_queue(&input_queue);
    err = badge_hid_init(input_queue);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "USB HID host failed: %s", esp_err_to_name(err));
        report("the USB host did not start");
        bsp_power_set_usb_host_boost_enabled(false);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "USB HID host started");
    report("the USB host started");

    static char last[200], now[200];
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        describe(now, sizeof(now));
        if (strcmp(now, last) != 0) {
            memcpy(last, now, sizeof(last));
            report(now);
        }
    }
}

void usb_mouse_stop_report(void) {
    stopping = true;
}

void usb_mouse_start(void) {
    // The HID host logs every report.
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);
    steps = xQueueCreate(64, sizeof(usb_mouse_step_t));
    xTaskCreatePinnedToCore(usb_mouse_task, "ab-usb", 6144, NULL, 4, NULL, 1);
}

void usb_mouse_sample(const badge_hid_state_t* state) {
    static int     x, y, scroll;
    static uint8_t buttons, pressed;
    static bool    seen;

    if (state->sequence != latest.sequence) {
        taskENTER_CRITICAL(&latest_lock);
        latest = *state;
        taskEXIT_CRITICAL(&latest_lock);
    }
    if (steps == NULL || (!state->mouse_seen && !seen)) {
        return;
    }
    if (!seen) {
        // First report: start counting from here.
        ESP_LOGI(TAG, "Mouse connected: %s %s", state->manufacturer, state->product);
        x      = state->mouse_x;
        y      = state->mouse_y;
        scroll = state->mouse_scroll;
        seen   = true;
    }
    // button1 left, button2 right, button3 middle. A mouse that is pulled out holds none.
    const uint8_t now = state->mouse_seen ? state->mouse.buttons.val & 0x07 : 0;
    pressed |= state->mouse_pressed & 0x07;
    const usb_mouse_step_t step = {
        .dx      = state->mouse_x - x,
        .dy      = state->mouse_y - y,
        .wheel   = state->mouse_scroll - scroll,
        .ms      = abp_ticks_ms(),
        .buttons = now,
        .pressed = pressed,
    };
    if (step.dx == 0 && step.dy == 0 && step.wheel == 0 && pressed == 0 && now == buttons) {
        return;
    }
    // With a full queue the next sample tries again, with all that came since.
    if (xQueueSend(steps, &step, 0) == pdTRUE) {
        x       = state->mouse_x;
        y       = state->mouse_y;
        scroll  = state->mouse_scroll;
        buttons = now;
        pressed = 0;
    }
}

bool usb_mouse_poll(usb_mouse_step_t* step) {
    return steps != NULL && xQueueReceive(steps, step, 0) == pdTRUE;
}
