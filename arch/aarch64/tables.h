/* Each kernel links its own pool. Only use before enabling translation. */
#pragma once
#include "arm.h"

u64 tables[TABLES][512] __attribute__((section(".tables"), aligned(PAGE)));
static u64 low[2][512] __attribute__((aligned(PAGE)));
static unsigned next = 1;

#define AF (1ull << 10)
#define NORMAL (AF | (3 << 8) | (1 << 2) | (1ull << 54))
#define RO (1ull << 7)
#define PXN (1ull << 53)
#define DEVICE (AF | PXN | (1ull << 54))

static u64 *slot(u64 va, int last) {
    u64 *t = tables[0];
    for (int shift = 39; shift > last; shift -= 9) {
        u64 *e = &t[va >> shift & 511];
        if (!*e) {
            if (next >= TABLES) for (;;) __asm__ volatile("wfe");
            *e = (u64)tables[next++] | 3;
        }
        t = (u64 *)(*e & ~3ull);
    }
    return &t[va >> last & 511];
}

void use_tables(void) {
    /* 4 KiB granules, 32-bit PA, inner shareable WB table walks.
     * MAIR[0] Device-nGnRnE, MAIR[1] Normal WB. */
    u64 tcr = 25 | (1 << 8) | (1 << 10) | (3 << 12) | (16 << 16) |
              (1 << 24) | (1 << 26) | (3 << 28) | (2ull << 30);
    __asm__ volatile(
        "dsb sy; msr mair_el1,%0; msr tcr_el1,%1;"
        "msr ttbr0_el1,%2; msr ttbr1_el1,%3;"
        "isb; tlbi vmalle1; dsb sy; isb"
        :: "r"(0xff00ull), "r"(tcr), "r"(low), "r"(tables) : "memory");
}
