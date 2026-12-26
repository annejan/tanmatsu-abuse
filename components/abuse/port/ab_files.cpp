// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The engine's messages, its end and its files (ab_prefix.h).
//
// The engine writes three kinds of files: saved games and light.tbl, with
// the save folder in the name, and hardness.lsp (the difficulty), next to
// the game's own file of that name. The last one goes to the save folder
// too, and is read from there first: the game's files stay as they came.

#include <errno.h>
#include <fcntl.h>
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
void  ab_exit(int status) __attribute__((noreturn));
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
    if (!writes && strncmp(path, data, n) == 0 && strncmp(path + n, "levels/demo", 11) == 0 && access(path, R_OK) != 0) {
        snprintf(text, sizeof(text), "%slevels/mac/%s", data, path + n + 7);
        path = text;
    }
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
