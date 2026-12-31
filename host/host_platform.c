// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// ab_platform.h on a PC, without a window. The input comes from a script, a
// "shot" of it writes a PPM file, the sound goes to a raw file, and the end
// prints how long a frame took.
//
//   abhost <data folder> <output folder> <seconds> [script] -- [the engine's options]
//
// The saves go to the output folder. The script: port/ab_script.h.
// ABHOST_FAST=1: the clock is not the PC's but jumps over every wait, so a
// long run takes seconds. The sound is then made on the game's thread.
// ABHOST_COUNT=<file>: with ABHOST_FAST, the instructions between two waits
// of the game's thread, one line for each wait of 10 ms and more.
// ABHOST_CARD=1: every file from the disk, none kept in memory.
//
// abhost_usb is the same with the badge's own USB input code (usb_sim.c). It
// needs the PC's clock.

#include <linux/perf_event.h>
#include <malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "ab_platform.h"
#include "ab_script.h"
#ifdef ABHOST_USB
#include "ab_input.h"
#include "usb_sim.h"
#endif

static char             data_dir[300], out_dir[300];
static uint32_t         run_ms = 10000;
static bool             fast;
static uint64_t         fast_us;
static uint16_t         buffer[ABP_MAX_W * ABP_MAX_H];
static int              shots, frames;
static uint64_t         mixed;
static abp_audio_fill_t fill_fn;
static FILE*            sound;
static volatile bool    sound_on;
static pthread_t        sound_thread;
static pthread_mutex_t  lock = PTHREAD_MUTEX_INITIALIZER;

// The badge ends a game that makes no progress for 30 seconds
// (tpk_crashlog_progress() in ab_tanmatsu.c). The same places here, and the
// longest time between two of them.
static uint64_t progress_last, progress_worst;
static uint64_t real_us(void);
static void     progress(void) {
    const uint64_t now = real_us();
    if (now - progress_last > progress_worst) {
        progress_worst = now - progress_last;
    }
    progress_last = now;
}

static FILE* counts;
static int   counter = -1;

static uint64_t instructions(void) {
    uint64_t v = 0;
    if (counter < 0 || read(counter, &v, sizeof(v)) != sizeof(v)) {
        return 0;
    }
    return v;
}

static void count_start(const char* path) {
    struct perf_event_attr a = {0};
    a.type                   = PERF_TYPE_HARDWARE;
    a.size                   = sizeof(a);
    a.config                 = PERF_COUNT_HW_INSTRUCTIONS;
    a.exclude_kernel         = 1;
    a.exclude_hv             = 1;
    counter                  = (int)syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
    counts                   = counter < 0 ? NULL : fopen(path, "w");
    if (counts == NULL) {
        printf("host: no instruction counter\n");
    }
}

static uint64_t real_us(void) {
    static uint64_t first;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const uint64_t now = (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
    if (first == 0) {
        first = now;
    }
    return now - first;
}

static uint64_t now_us(void) {
    return fast ? fast_us : real_us();
}

static void make_sound(void) {
    int16_t block[512 * 2];
    while (sound_on && mixed < now_us() * ABP_AUDIO_RATE / 1000000) {
        fill_fn(block, 512);
        if (sound != NULL) {
            fwrite(block, 4, 512, sound);
        }
        mixed += 512;
    }
}

static void* sound_main(void* arg) {
    (void)arg;
    while (sound_on) {
        make_sound();
        usleep(2000);
    }
    return NULL;
}

// The game has a stack of its own, painted, to see how much of it it uses.
#define STACK (8 << 20)
static uint8_t* stack;
#ifdef ABHOST_HEAP
extern size_t   heap_now, heap_peak, heap_largest;
extern unsigned heap_blocks;
#endif

static void __attribute__((noreturn)) finish(void) {
    ab_volume_save(true);
    size_t unused = 0;
    while (unused < STACK && stack[unused] == 0xa5) {
        unused++;
    }
    char lisp[120];
    ab_lisp_stats(lisp, sizeof(lisp));
    printf("host: game stack %zu bytes; %s\n", STACK - unused, lisp);
#ifdef ABHOST_HEAP
    printf("host: heap now %zu, peak %zu, largest block %zu, blocks %u\n", heap_now, heap_peak, heap_largest,
           heap_blocks);
#endif
    unsigned card, memory;
    ab_files_stats(&card, &memory);
    printf("host: %u files opened on the card, %u in memory\n", card, memory);
    abp_stats_t s;
    abp_take_stats(&s);
    printf("host: %d pictures in %u ms; mixer %.2f ms a second of sound; heap %zu; real time %.1f s\n", frames,
           abp_ticks_ms(), mixed ? s.mix_us / 1000.0 / ((double)mixed / ABP_AUDIO_RATE) : 0.0, mallinfo2().uordblks,
           (double)real_us() / 1e6);
    printf("host: at most %.2f s without a sign of progress\n", (double)progress_worst / 1e6);
    fflush(NULL);
    _exit(0);
}

uint16_t* abp_picture(void) {
    return buffer;
}

void abp_present(const uint16_t* p, int w, int h, float aspect) {
    (void)aspect;
    progress();
    frames++;
    if (ab_script_take_shot()) {
        char name[512];
        snprintf(name, sizeof(name), "%sshot%03d.ppm", out_dir, shots++);
        FILE* f = fopen(name, "wb");
        if (f != NULL) {
            fprintf(f, "P6\n%d %d\n255\n", w, h);
            for (int i = 0; i < w * h; i++) {
                const uint8_t rgb[3] = {(uint8_t)((p[i] >> 11) << 3), (uint8_t)(((p[i] >> 5) & 63) << 2),
                                        (uint8_t)((p[i] & 31) << 3)};
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
        printf("host: %u ms: %s\n", abp_ticks_ms(), name);
    }
}

uint32_t abp_ticks_ms(void) {
    return (uint32_t)(now_us() / 1000);
}

uint32_t abp_micros(void) {
    return (uint32_t)real_us();
}

void abp_delay_ms(uint32_t ms) {
    if (fast) {
        static uint64_t last;
        if (counts != NULL && ms >= 10) {
            fprintf(counts, "%u %llu\n", abp_ticks_ms(), (unsigned long long)(instructions() - last));
        }
        fast_us += (ms ? ms : 1) * 1000;
        if (sound_on) {
            make_sound();
        }
        if (ms >= 10) {
            last = instructions();
        }
    } else {
        usleep(ms * 1000);
    }
    progress();
}

bool abp_poll(abp_event_t* ev) {
    progress();
    const uint32_t now = abp_ticks_ms();
    if (now >= run_ms || ab_script_ended()) {
        finish();
    }
#ifdef ABHOST_USB
    return ab_script_poll(now, ev) || ab_input_poll(ev);
#else
    return ab_script_poll(now, ev);
#endif
}

void abp_pad(abp_pad_t* out) {
#ifdef ABHOST_USB
    ab_input_pad(out);  // the script's "pad" lines are reports of the USB device
#else
    *out = (abp_pad_t){0};
    ab_script_pad(out);
#endif
}

void* abp_large_alloc(size_t size) {
    return malloc(size);
}

void abp_large_release(void* data) {
    free(data);
}

size_t abp_large_free(void) {
    return (size_t)20 << 20;
}

static void* background_main(void* work) {
    ((void (*)(void))work)();
    return NULL;
}

// With the clock that jumps, at once: a run then gives the same each time.
// ABHOST_CARD=1: not at all, to compare.
bool abp_background(void (*work)(void)) {
    if (getenv("ABHOST_CARD") != NULL) {
        return false;
    }
    if (fast) {
        work();
        return true;
    }
    pthread_t thread;
    return pthread_create(&thread, NULL, background_main, (void*)work) == 0 && pthread_detach(thread) == 0;
}

bool abp_audio_start(abp_audio_fill_t fill) {
    char name[512];
    snprintf(name, sizeof(name), "%ssound-44100-s16-stereo.raw", out_dir);
    printf("host: volume %d\n", ab_volume());  // -1: the launcher's
    sound    = fopen(name, "wb");
    fill_fn  = fill;
    sound_on = true;
    if (!fast) {
        pthread_create(&sound_thread, NULL, sound_main, NULL);
    }
    return true;
}

// The launcher's volume is 70 here.
void abp_volume_step(int percent) {
    const int volume = (ab_volume() < 0 ? 70 : ab_volume()) + percent;
    ab_volume_set(volume < 0 ? 0 : volume > 100 ? 100 : volume);
}

void abp_audio_stop(void) {
    sound_on = false;
    if (!fast) {
        pthread_join(sound_thread, NULL);
    }
}

void abp_audio_lock(void) {
    pthread_mutex_lock(&lock);
}

void abp_audio_unlock(void) {
    pthread_mutex_unlock(&lock);
}

void abp_hang(void) {
    printf("host: hang on purpose\n");
    finish();
}

void abp_log(bool error, const char* line) {
    printf("%s: %u: %s\n", error ? "stderr" : "engine", abp_ticks_ms(), line);
}

const char* abp_data_dir(void) {
    progress();
    return data_dir;
}

const char* abp_save_dir(void) {
    return out_dir;
}

void abp_exit(int status, const char* why) {
    printf("host: exit(%d) %s\n", status, why);
    finish();
}

static char* args[32] = {"abuse"};
static int   arg_count = 1;

static void* game_main(void* unused) {
    (void)unused;
    if (getenv("ABHOST_COUNT") != NULL) {
        count_start(getenv("ABHOST_COUNT"));
    }
    abuse_main(arg_count, args);
    abp_exit(0, "");
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        fprintf(stderr, "abhost <data folder> <output folder> <seconds> [script] -- [the engine's options]\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    fast = getenv("ABHOST_FAST") != NULL;
    snprintf(data_dir, sizeof(data_dir), "%s/", argv[1]);
    snprintf(out_dir, sizeof(out_dir), "%s/", argv[2]);
    mkdir(out_dir, 0777);
    run_ms = (uint32_t)(atof(argv[3]) * 1000);
    int at = 4;
    if (at < argc && strcmp(argv[at], "--") != 0) {
#ifdef ABHOST_USB
        if (!usb_sim_start(argv[at], abp_ticks_ms)) {
            return 2;
        }
#endif
        if (!ab_script_load(argv[at++])) {
            fprintf(stderr, "no script\n");
            return 2;
        }
    }
    if (at < argc && strcmp(argv[at], "--") == 0) {
        at++;
    }
    while (at < argc && arg_count < 31) {
        args[arg_count++] = argv[at++];
    }
    stack = memalign(65536, STACK);
    memset(stack, 0xa5, STACK);
    pthread_attr_t attr;
    pthread_t      game;
    pthread_attr_init(&attr);
    pthread_attr_setstack(&attr, stack, STACK);
    pthread_create(&game, &attr, game_main, NULL);
    pthread_join(game, NULL);
}
