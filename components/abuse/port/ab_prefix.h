// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Included before every file of the engine. Its messages go to the port's
// log, its exit() to the port, and its writes to the save folder.
// The system's headers come first, so that these names change the engine only.

#pragma once

#ifdef __cplusplus
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctype.h>
#include <fcntl.h>
#include <new>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

extern "C" {
int   ab_printf(const char* format, ...) __attribute__((format(printf, 1, 2)));
int   ab_fprintf(FILE* f, const char* format, ...) __attribute__((format(printf, 2, 3)));
FILE* ab_fopen(const char* path, const char* mode);
int   ab_open(const char* path, int flags, int mode = 0);
int   ab_read(int fd, void* buffer, size_t count);
long  ab_lseek(int fd, long offset, int whence);
int   ab_close(int fd);
void  ab_exit(int status) __attribute__((noreturn));
int   abuse_main(int argc, char* argv[]);  // the main() of game.cpp
}

#ifdef __riscv
// int32_t is a long here: the pairs that common.h does not have.
static inline long Min(long a, int b) { return a < b ? a : b; }
static inline long Max(long a, int b) { return a > b ? a : b; }
static inline long Min(int a, long b) { return a < b ? a : b; }
static inline long Max(int a, long b) { return a > b ? a : b; }
#endif

#define printf  ab_printf
#define fprintf ab_fprintf
#define fopen   ab_fopen
#define exit    ab_exit
#endif
