// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Counts the heap of a 32 bit build (-DM32=ON -DHEAP=ON): the C++ library is
// linked in, so that `new` is counted too.
#include <malloc.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

size_t   heap_now, heap_peak, heap_largest;
unsigned heap_blocks;

void* __real_malloc(size_t n);
void* __real_calloc(size_t a, size_t b);
void* __real_realloc(void* p, size_t n);
void  __real_free(void* p);

static void* add(void* p, size_t asked) {
    if (p != NULL) {
        heap_now += malloc_usable_size(p);
        heap_blocks++;
        heap_peak    = heap_now > heap_peak ? heap_now : heap_peak;
        heap_largest = asked > heap_largest ? asked : heap_largest;
    }
    return p;
}
static void take(void* p) {
    if (p != NULL) {
        heap_now -= malloc_usable_size(p);
        heap_blocks--;
    }
}
void* __wrap_malloc(size_t n) {
    return add(__real_malloc(n), n);
}
void* __wrap_calloc(size_t a, size_t b) {
    return add(__real_calloc(a, b), a * b);
}
void* __wrap_realloc(void* p, size_t n) {
    take(p);
    return add(__real_realloc(p, n), n);
}
void __wrap_free(void* p) {
    take(p);
    __real_free(p);
}
char* __wrap_strdup(const char* s) {
    const size_t n = strlen(s) + 1;
    return memcpy(__wrap_malloc(n), s, n);
}
