// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// memcpy() and memset() with a loop of 32 bit words, as a CPU without vector
// instructions does it: for counting instructions (-DWORDS=ON).
#include <stddef.h>
#include <stdint.h>
void* __wrap_memcpy(void* to, const void* from, size_t n) {
    volatile uint32_t*       d = to;
    const volatile uint32_t* s = from;
    size_t                   i = 0;
    for (; i < n / 4; i++) d[i] = s[i];
    for (i *= 4; i < n; i++) ((volatile uint8_t*)to)[i] = ((const volatile uint8_t*)from)[i];
    return to;
}
void* __wrap_memset(void* to, int v, size_t n) {
    volatile uint32_t* d = to;
    const uint32_t     w = 0x01010101u * (uint8_t)v;
    size_t             i = 0;
    for (; i < n / 4; i++) d[i] = w;
    for (i *= 4; i < n; i++) ((volatile uint8_t*)to)[i] = (uint8_t)v;
    return to;
}
