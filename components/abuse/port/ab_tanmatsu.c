// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The badge below ab_platform.h, and the game's start and end. After
// tanmatsu-tyrian's ty_tanmatsu.c.

#include "ab_tanmatsu.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/device.h"
#include "bsp/power.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_heartbeat.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"
#include "ab_input.h"
#include "ab_platform.h"
#include "ab_script.h"
#include "usb_mouse.h"

_Static_assert(TPK_AUDIO_SAMPLE_RATE == ABP_AUDIO_RATE, "set CONFIG_TPK_AUDIO_SAMPLE_RATE");

static const char TAG[] = "abuse";

#define GAME_STACK       (128 * 1024)  // 36 to 42 KB on a PC
#define LEAVE_TIMEOUT_MS 3000  // how long the game gets to stop after the power button

static ab_fatal_fn  show_error;
static TaskHandle_t game_handle, leave_handle;
static atomic_bool  quit_asked;
static bool         display_ready, scripted;
static uint16_t*    pictures[3];  // one on its way to the panel, one waiting, one to draw into
static int          picture_number, shots;
static uint32_t     waited_us, busy_worst;  // for the heartbeat line
static int64_t      wait_end;

static void __attribute__((noreturn)) quit_to_launcher(void) {
    // The game that ends and the power button can both get here.
    static atomic_flag quitting = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&quitting)) {
        for (;;) {
            vTaskDelay(portMAX_DELAY);
        }
    }
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Quitting to the launcher");
    tpk_heartbeat_quit();
#ifndef AB_RELEASE
    tpk_profiler_stop(AB_GAME_DIR "/profile.bin");
#endif
    // Nothing may keep running that could hold the badge on a blank screen:
    // the sound, the last picture, USB.
    tpk_audio_stop();
    for (int i = 0; i < 50 && !ab_files_stop(); i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (display_ready) {
        tpk_display_present_wait_ms(500);
    }
    ab_input_stop();
    ab_volume_save(true);
    usb_mouse_stop_report();
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
    tpk_sdlog_flush();
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

// The engine's exit(). An error goes on the screen.
void abp_exit(int status, const char* why) {
    ESP_LOGI(TAG, "The engine ended (%d) %s", status, why);
    if (status != 0) {
        static char text[400];
        snprintf(text, sizeof(text),
                 "The game stopped:\n%.200s\n\nAre all files of Abuse in " AB_FOLDER "\non the SD card, and whole?",
                 why[0] != '\0' ? why : "an error without a text");
        tpk_heartbeat_note("%s", text);
        tpk_crashlog_pause(true);
        tpk_audio_stop();
        if (display_ready) {
            tpk_display_present_wait_ms(500);
        }
        ab_input_stop();
        if (!scripted && show_error != NULL) {
            show_error(text);  // waits for a key and starts the launcher
        }
    }
    quit_to_launcher();
}

// A failed allocation is logged at once, at most 5 lines a second.
static void alloc_failed(size_t size, uint32_t caps, const char* function) {
    static int64_t window_us;
    static int     lines;
    const int64_t  now = esp_timer_get_time();
    if (now - window_us > 1000000) {
        window_us = now;
        lines     = 0;
    }
    if (++lines <= 5) {
        ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free, PSRAM %u free", (unsigned)size,
                 (unsigned)caps, function ? function : "?", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    }
}

// args.txt: options of the engine, for tests: "-f levels/level02.spe",
// "-view 400 240", "-nosound".
static void game_task(void* arg) {
    (void)arg;
    static char* argv[16] = {"abuse"};
    static char  text[240];
    int          argc = 1;

    for (int i = 0; i < 3; i++) {
        pictures[i] = tpk_display_alloc_buffer(ABP_MAX_W, ABP_MAX_H);
    }
    if (pictures[0] == NULL || pictures[1] == NULL || pictures[2] == NULL ||
        tpk_display_init(ABP_MAX_W, ABP_MAX_H) != ESP_OK) {
        abp_exit(1, "error: could not start the display");
    }
    display_ready = true;

    FILE* f = fopen(AB_GAME_DIR "/args.txt", "r");
    if (f != NULL) {
        text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
        fclose(f);
        char* rest = NULL;
        for (char* word = strtok_r(text, " \r\n", &rest); word != NULL && argc < 15;
             word       = strtok_r(NULL, " \r\n", &rest)) {
            argv[argc++] = word;
            ESP_LOGI(TAG, "argument: %s", word);
        }
    }
    wait_end = esp_timer_get_time();
    abuse_main(argc, argv);
    abp_exit(0, "");
}

// The port's part of the heartbeat line: where the time goes.
static void extra(char* text, size_t size) {
    static int64_t  last_us;
    static uint32_t last_idle[2], last_total;
    abp_stats_t     s;
    abp_take_stats(&s);
    const int64_t  now    = esp_timer_get_time();
    const uint32_t ms     = (uint32_t)((now - last_us) / 1000);
    const uint32_t frames = s.frames > 0 ? s.frames : 1;
    last_us               = now;
    int idle[2]           = {-1, -1};
#if CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS
    const uint32_t total = (uint32_t)portGET_RUN_TIME_COUNTER_VALUE();
    for (int c = 0; c < 2; c++) {
        const uint32_t v = (uint32_t)ulTaskGetIdleRunTimeCounterForCore(c);
        if (total != last_total) {
            idle[c] = (int)(100ull * (v - last_idle[c]) / (total - last_total));
        }
        last_idle[c] = v;
    }
    last_total = total;
#endif
    tpk_display_stats_t d;
    tpk_display_get_stats(&d);
    const uint32_t waited = waited_us, worst = busy_worst;
    waited_us = busy_worst = 0;
    char lisp[120];
    ab_lisp_stats(lisp, sizeof(lisp));
    unsigned card, memory;
    ab_files_stats(&card, &memory);
    snprintf(text, size,
             "a frame: busy at most %u us, convert %u us, present %u us; spare %u ms/s; sound %u ms/s, worst block %u us; "
             "idle %d%% %d%%; shown %u, replaced %u; files: card %u, memory %u; %s",
             (unsigned)worst,
             (unsigned)(s.convert_us / frames), (unsigned)(s.present_us / frames),
             (unsigned)(ms ? waited / ms : 0), (unsigned)(ms ? s.mix_us / ms : 0), (unsigned)s.mix_worst, idle[0],
             idle[1], (unsigned)d.presented, (unsigned)d.replaced, card, memory, lisp);
}

// The power button. The game gets a quit request and ends. A game that loads
// or hangs does not: a second press, or some seconds, and this task ends it.
static void leave_task(void* arg) {
    (void)arg;
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LEAVE_TIMEOUT_MS));
    ESP_LOGW(TAG, "The game did not stop by itself");
    quit_to_launcher();
}

void ab_tanmatsu_leave(void) {
    if (leave_handle != NULL) {
        xTaskNotifyGive(leave_handle);
        return;
    }
    ESP_LOGI(TAG, "Power button: leaving");
    atomic_store(&quit_asked, true);
    // 8 KB: the quit flushes files and stops USB on this stack.
    if (xTaskCreatePinnedToCore(leave_task, "ab-leave", 8192, NULL, 7, &leave_handle, 1) != pdPASS) {
        leave_handle = NULL;
    }
}

static SemaphoreHandle_t audio_mutex;

void ab_tanmatsu_start(ab_fatal_fn fatal) {
    show_error = fatal;
#if CONFIG_PM_ENABLE
    // The sdkconfig turns on frequency scaling. The game wants full speed.
    static esp_pm_lock_handle_t pm_lock;
    if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "abuse", &pm_lock) == ESP_OK) {
        esp_pm_lock_acquire(pm_lock);
    }
#endif
    heap_caps_register_failed_alloc_callback(alloc_failed);
    audio_mutex = xSemaphoreCreateRecursiveMutex();

    // script.txt is input for a run with nobody there. In every build, so
    // that the release build can be tested as it is. Such a run keeps a
    // record on the card: the release build has no log.
    scripted = ab_script_load(AB_GAME_DIR "/script.txt");
    tpk_heartbeat_set_extra(extra);
    if (scripted) {
        ESP_LOGW(TAG, "Input from " AB_GAME_DIR "/script.txt");
        tpk_heartbeat_record(AB_RECORD);
    }
    usb_mouse_start();
    ab_input_start();

    if (xTaskCreatePinnedToCoreWithCaps(game_task, "ab-game", GAME_STACK, NULL, 5, &game_handle, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        abp_exit(1, "error: not enough memory to start the game");
    }
    tpk_heartbeat_watch_stack(game_handle);
#ifndef AB_RELEASE
    tpk_heartbeat_start(5);
    // The last minute before the quit, for port-kit/tools/profile_report.py.
    tpk_profiler_start(game_handle, 0);
#endif
    tpk_crashlog_watch();
}

// ab_platform.h

uint16_t* abp_picture(void) {
    // Of three pictures one is always free: a picture that still waits for
    // the panel is replaced by a newer one.
    for (;;) {
        for (int i = 1; i <= 3; i++) {
            const int next = (picture_number + i) % 3;
            if (!tpk_display_picture_busy(pictures[next])) {
                picture_number = next;
                return pictures[next];
            }
        }
        vTaskDelay(1);
    }
}

void abp_present(const uint16_t* picture, int w, int h, float aspect) {
    tpk_display_set_pixel_aspect(aspect);
    tpk_display_present_async_sized(picture, (size_t)w, (size_t)h, (size_t)w);
    tpk_heartbeat_frame();
    tpk_crashlog_progress();
    if (scripted && ab_script_take_shot()) {
        char name[80];
        snprintf(name, sizeof(name), AB_GAME_DIR "/shot%03d.raw", shots++);
        // Not inside the log call: a release build compiles that out.
        const esp_err_t err = tpk_display_dump_picture(name, picture, (size_t)w, (size_t)h, (size_t)w, false);
        ESP_LOGI(TAG, "script: %s %s", name, esp_err_to_name(err));
        tpk_heartbeat_note("%s %s", name, err == ESP_OK ? "written" : "NOT written");
    }
}

uint32_t abp_ticks_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

uint32_t abp_micros(void) {
    return (uint32_t)esp_timer_get_time();
}

// The engine waits here for its next frame. "Busy" is the time between two
// such waits: a frame's own work, and the loading of a level.
void abp_delay_ms(uint32_t ms) {
    const int64_t  start = esp_timer_get_time();
    const uint32_t busy  = (uint32_t)(start - wait_end);
    if (busy > busy_worst) {
        busy_worst = busy;
    }
    vTaskDelay(pdMS_TO_TICKS(ms));
    wait_end = esp_timer_get_time();
    waited_us += (uint32_t)(wait_end - start);
    tpk_crashlog_progress();
}

bool abp_poll(abp_event_t* ev) {
    tpk_crashlog_progress();
    if (atomic_exchange(&quit_asked, false)) {
        *ev = (abp_event_t){.type = ABP_QUIT};
        return true;
    }
    if (scripted) {
        if (ab_script_poll(abp_ticks_ms(), ev)) {
            return true;
        }
        if (ab_script_ended()) {
            tpk_heartbeat_note("the script's end");
            quit_to_launcher();
        }
    }
    return ab_input_poll(ev);
}

void abp_pad(abp_pad_t* out) {
    ab_input_pad(out);
    if (scripted) {
        ab_script_pad(out);
    }
}

// 128 bytes is the cache line: only then the card writes straight into PSRAM.
void* abp_large_alloc(size_t size) {
    return heap_caps_aligned_alloc(128, (size + 127) & ~(size_t)127, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void abp_large_release(void* data) {
    heap_caps_free(data);
}

size_t abp_large_free(void) {
    return heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
}

static void background_task(void* arg) {
    ((void (*)(void))arg)();
    vTaskDelete(NULL);
}

// Below the game and the sound, on the sound's core: that one has room.
bool abp_background(void (*work)(void)) {
    return xTaskCreatePinnedToCore(background_task, "ab-files", 6144, (void*)work, 2, NULL, 1) == pdPASS;
}

bool abp_audio_start(abp_audio_fill_t fill) {
    // app_main() made the first call of tpk_audio_launcher_volume(): this task
    // has its stack in PSRAM and may not read the flash chip.
    const bool own    = ab_volume() >= 0;
    const int  volume = own ? ab_volume() : tpk_audio_launcher_volume();
    tpk_audio_set_volume(volume);
    ESP_LOGI(TAG, "Volume %d, %s", volume, own ? "set in the game" : "the launcher's");
    tpk_heartbeat_note("volume %d, %s", volume, own ? "set in the game" : "the launcher's");
    return tpk_audio_start(fill) == ESP_OK;
}

void abp_volume_step(int percent) {
    int volume = tpk_audio_get_volume() + percent;
    volume     = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    tpk_audio_set_volume(volume);
    ab_volume_set(volume);
    if (scripted) {
        tpk_heartbeat_note("volume %d, set in the game", volume);
    }
}

void abp_audio_stop(void) {
    tpk_audio_stop();
}

void abp_audio_lock(void) {
    xSemaphoreTakeRecursive(audio_mutex, portMAX_DELAY);
}

void abp_audio_unlock(void) {
    xSemaphoreGiveRecursive(audio_mutex);
}

void abp_hang(void) {
    tpk_heartbeat_note("hang on purpose");
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}

void abp_log(bool error, const char* line) {
    if (error) {
        ESP_LOGW("engine", "%s", line);
        tpk_heartbeat_note("%s", line);
    } else {
        ESP_LOGI("engine", "%s", line);
    }
}

// The engine asks for this at each file it opens: loading is progress.
const char* abp_data_dir(void) {
    tpk_crashlog_progress();
    return AB_GAME_DIR "/";
}

const char* abp_save_dir(void) {
    return AB_SAVE_DIR "/";
}

// The player's name, for a game over a network.
char* getlogin(void) {
    static char name[] = "Player";
    return name;
}
