// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The engine's messages, its end and its files (ab_prefix.h).
//
// The engine writes three kinds of files: saved games and light.tbl, with
// the save folder in the name, and hardness.lsp (the difficulty), next to
// the game's own file of that name. The last one goes to the save folder
// too, and is read from there first: the game's files stay as they came.

//
// The game's files stay in memory. The engine opens one file after the other
// for the pictures and sounds it meets, also in the middle of a fight, and an
// open() costs the most on the card. After the start a background task reads
// all of them once, whole: 12 MB. Until a file is in memory, the engine reads
// it from the card as before.

#include <atomic>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ab_platform.h"

extern "C" {
int   ab_printf(const char* format, ...) __attribute__((format(printf, 1, 2)));
int   ab_fprintf(FILE* f, const char* format, ...) __attribute__((format(printf, 2, 3)));
FILE* ab_fopen(const char* path, const char* mode);
int   ab_open(const char* path, int flags, int mode);
int   ab_read(int fd, void* buffer, size_t count);
long  ab_lseek(int fd, long offset, int whence);
int   ab_close(int fd);
void  ab_exit(int status) __attribute__((noreturn));
}

namespace {

struct kept_t {
    char*    name;  // below the data folder
    uint8_t* data;
    long     size;
};
const int        MOST_FILES = 600;
const size_t     KEEP_FREE  = 6u << 20;  // of the memory, for the game
kept_t           kept[MOST_FILES];
std::atomic<int> kept_count;  // the background task adds, the game reads
std::atomic<bool> stop_asked, reading;

// The open files that are in memory. The engine has two or three.
struct view_t {
    const kept_t* file;  // NULL: free
    long          at;
};
const int FIRST_VIEW = 1000;  // no real file has such a number
view_t    views[16];
unsigned  from_card, from_memory;

view_t* view_of(int fd) {
    return fd >= FIRST_VIEW ? &views[fd - FIRST_VIEW] : NULL;
}

const kept_t* find_kept(const char* name) {
    const int count = kept_count.load(std::memory_order_acquire);
    for (int i = 0; i < count; i++) {
        if (strcasecmp(kept[i].name, name) == 0) {  // as FAT compares them
            return &kept[i];
        }
    }
    return NULL;
}

void keep_file(const char* path, const char* name) {
    const int count = kept_count.load(std::memory_order_relaxed);
    if (count == MOST_FILES) {
        return;
    }
    const int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return;
    }
    const long size = lseek(fd, 0, SEEK_END);
    uint8_t*   data = NULL;
    if (size > 0 && lseek(fd, 0, SEEK_SET) == 0 && abp_large_free() > (size_t)size + KEEP_FREE) {
        data = (uint8_t*)abp_large_alloc((size_t)size);
    }
    long got = 0;
    while (data != NULL && got < size && !stop_asked) {
        // Pieces: the game may want the card in between.
        const long n = (long)read(fd, data + got, (size_t)(size - got < 65536 ? size - got : 65536));
        if (n <= 0) {
            break;
        }
        got += n;
    }
    close(fd);
    char* own = data != NULL && got == size ? strdup(name) : NULL;
    if (own == NULL) {
        abp_large_release(data);
        return;
    }
    kept[count] = {own, data, size};
    kept_count.store(count + 1, std::memory_order_release);
}

void keep_folder(const char* name) {
    char path[200];
    snprintf(path, sizeof(path), "%s%s", abp_data_dir(), name);
    DIR* d = opendir(path);
    if (d == NULL) {
        return;
    }
    while (struct dirent* de = readdir(d)) {
        if (stop_asked) {
            break;
        }
        char below[120];
        if (de->d_name[0] == '.' ||
            snprintf(below, sizeof(below), "%s/%s", name, de->d_name) >= (int)sizeof(below)) {
            continue;
        }
        if (de->d_type == DT_DIR) {
            keep_folder(below);
        } else {
            snprintf(path, sizeof(path), "%s%s", abp_data_dir(), below);
            keep_file(path, below);
        }
    }
    closedir(d);
}

void keep_all(void) {
    const uint32_t start = abp_ticks_ms();
    // The enemies first.
    for (const char* name : {"art", "sfx", "levels"}) {
        keep_folder(name);
    }
    long size = 0;
    for (int i = 0; i < kept_count; i++) {
        size += kept[i].size;
    }
    char text[80];
    snprintf(text, sizeof(text), "%d files in memory, %ld KB, in %u ms", (int)kept_count, size / 1024,
             (unsigned)(abp_ticks_ms() - start));
    abp_log(true, text);
    reading = false;
}

}  // namespace

void ab_files_keep(void) {
    static bool started;
    if (!started) {
        started = true;
        reading = true;
        if (!abp_background(keep_all)) {
            reading = false;
        }
    }
}

bool ab_files_stop(void) {
    stop_asked = true;
    return !reading;
}

void ab_files_stats(unsigned* card, unsigned* memory) {
    *card     = from_card;
    *memory   = from_memory;
    from_card = from_memory = 0;
}

int ab_read(int fd, void* buffer, size_t count) {
    view_t* v = view_of(fd);
    if (v == NULL) {
        return (int)read(fd, buffer, count);
    }
    const long left = v->file->size - v->at;
    const long n    = left <= 0 ? 0 : (long)count < left ? (long)count : left;
    memcpy(buffer, v->file->data + v->at, (size_t)n);
    v->at += n;
    return (int)n;
}

long ab_lseek(int fd, long offset, int whence) {
    view_t* v = view_of(fd);
    if (v == NULL) {
        return (long)lseek(fd, offset, whence);
    }
    const long to = offset + (whence == SEEK_CUR ? v->at : whence == SEEK_END ? v->file->size : 0);
    if (to < 0) {
        return -1;
    }
    return v->at = to;
}

int ab_close(int fd) {
    view_t* v = view_of(fd);
    if (v == NULL) {
        return close(fd);
    }
    v->file = NULL;
    return 0;
}

static char last_line[240];

// "<data>hardness.lsp" as "<saves>hardness.lsp"; NULL for another file.
static const char* own_copy(const char* path, char* text, size_t size) {
    const char*  data   = abp_data_dir();
    const size_t length = strlen(data);
    if (strncmp(path, data, length) != 0 || strcmp(path + length, "hardness.lsp") != 0) {
        return NULL;
    }
    snprintf(text, size, "%s%s", abp_save_dir(), path + length);
    return text;
}

FILE* ab_fopen(const char* path, const char* mode) {
    char        text[200];
    const char* own = own_copy(path, text, sizeof(text));
    if (own != NULL && (mode[0] != 'r' || access(own, R_OK) == 0)) {
        path = own;
    }
    return fopen(path, mode);
}

int ab_open(const char* path, int flags, int mode) {
    char        text[200];
    const char* own    = own_copy(path, text, sizeof(text));
    const bool  writes = (flags & O_ACCMODE) != O_RDONLY;
    if (own != NULL && (writes || access(own, R_OK) == 0)) {
        path = own;
    }
    // The demos of the title screen are in levels/mac/ of the released files,
    // and the game looks for them in levels/.
    const char* const data = abp_data_dir();
    const size_t      n    = strlen(data);
    if (!writes && strncmp(path, data, n) == 0 && strncmp(path + n, "levels/demo", 11) == 0 && find_kept(path + n) == NULL &&
        access(path, R_OK) != 0) {
        snprintf(text, sizeof(text), "%slevels/mac/%s", data, path + n + 7);
        path = text;
    }
    if (!writes && strncmp(path, data, n) == 0) {
        const kept_t* file = find_kept(path + n);
        for (int i = 0; file != NULL && i < (int)(sizeof(views) / sizeof(views[0])); i++) {
            if (views[i].file == NULL) {
                views[i] = {file, 0};
                from_memory++;
                return FIRST_VIEW + i;
            }
        }
    }
    from_card++;
    // The engine leaves the old file's end behind a shorter new one.
    return open(path, writes && !(flags & O_APPEND) ? flags | O_TRUNC : flags, mode);
}

// Whole lines for the log: the engine writes some in parts.
static void put(bool error, const char* format, va_list args) {
    static char   line[240];
    static size_t used;
    char          text[400];
    vsnprintf(text, sizeof(text), format, args);
    for (const char* p = text; *p != '\0'; p++) {
        if (*p == '\r') {
            used = 0;  // the next state of a progress bar
            continue;
        }
        if (*p != '\n') {
            line[used++] = *p;
        }
        if (*p == '\n' || used == sizeof(line) - 1) {
            line[used] = '\0';
            if (used > 0) {
                abp_log(error, line);
                memcpy(last_line, line, used + 1);
            }
            used = 0;
        }
    }
}

int ab_printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    put(false, format, args);
    va_end(args);
    return 0;
}

int ab_fprintf(FILE* f, const char* format, ...) {
    va_list args;
    va_start(args, format);
    int res = 0;
    if (f == stdout || f == stderr) {
        put(f == stderr, format, args);
    } else {
        res = vfprintf(f, format, args);
    }
    va_end(args);
    return res;
}

void ab_exit(int status) {
    abp_exit(status, last_line);
}
