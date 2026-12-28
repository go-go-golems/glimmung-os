/* Each kernel links its own pool. Only use before enabling translation. */
#pragma once
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/paging.h"

void forget_cached(const void *from, const void *to);

enum { TABLES = 11 };
u64 tables[TABLES][512] __attribute__((section(".tables"), aligned(PAGE)));
u64 low[2][512] __attribute__((aligned(PAGE)));
static unsigned next = 1;

/* The rest of an entry, which is 3 for a page and 1 for 2 MiB */
#define NORMAL (PTE_USED | PTE_SHARED | PTE_MEMORY | PTE_NO_USER_RUN)
#define RO PTE_READ_ONLY
#define PXN PTE_NO_KERNEL_RUN
#define DEVICE (PTE_USED | PXN | PTE_NO_USER_RUN)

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
