/* One transitional low block and the final 48-bit upper address space.
 * This function runs at the load address before enabling translation. */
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

/* Negative trials alter one entry before the first translation. Never
 * touch a live descriptor or change a mapping needed by the observer. */
static void damage(void) {
    const char *t = board.trial;
    u64 *last = slot(DIRECT + RAM_END - BLOCK, 21);
    if (same_text(t, "badtype")) *last = 2; /* reserved type */
    if (same_text(t, "badblock")) *last -= BLOCK;
    if (same_text(t, "badhole")) *last = 0;
    if (same_text(t, "badalias")) *slot(DIRECT + LOAD, 12) &= ~RO;
    if (same_text(t, "badguard"))
        *slot(STACK_TOP - (STACK_PAGES + 1) * PAGE, 12) =
            (u64)__stack_bottom | NORMAL | PXN | 3;
    if (same_text(t, "badtable")) tables[0][1] = board.uart | 3;
    if (same_text(t, "badcycle")) tables[0][1] = (u64)tables | 3;
}

u64 make_tables(void) {
    /* TTBR0, 39 bits. Only the low instructions up to the high branch. */
    low[0][1] = (u64)low[1] | 3;
    low[1][0] = RAM | NORMAL | RO | 1;

    /* TTBR1. The direct alias of code is read-only and never executable. */
    for (u64 p = RAM; p < RAM + BLOCK; p += PAGE) {
        u64 ro = p >= LOAD && p < (u64)__rw ? RO : 0;
        *slot(DIRECT + p, 12) = p | NORMAL | PXN | ro | 3;
    }
    for (u64 p = RAM + BLOCK; p < RAM_END; p += BLOCK)
        if (p != board.dt_block)
            *slot(DIRECT + p, 21) = p | NORMAL | PXN | 1;
    *slot(DIRECT + board.uart, 12) = board.uart | DEVICE | 3;
    *slot(DIRECT + board.gicd, 12) = board.gicd | DEVICE | 3;
    for (u32 i = 0; i < board.cpus; ++i) {
        u64 rd = board.gicr + i * RD_SIZE;
        *slot(DIRECT + rd, 12) = rd | DEVICE | 3;
        *slot(DIRECT + rd + SGI_OFFSET, 12) = (rd + SGI_OFFSET) | DEVICE | 3;
    }

    for (u64 p = LOAD; p < (u64)__stack_bottom; p += PAGE) {
        u64 flags = p < (u64)__ro ? RO : p < (u64)__rw ? RO | PXN : PXN;
        *slot(IMAGE_BASE + p - LOAD, 12) = p | NORMAL | flags | 3;
    }
    for (u64 p = (u64)__stack_bottom; p < (u64)__stack_top; p += PAGE) {
        u64 va = STACK_TOP - ((u64)__stack_top - p);
        if (p < (u64)__stack1_top) va -= PAGE;
        *slot(va, 12) = p | NORMAL | PXN | 3;
    }
    damage();
    use_tables();
    return (u64)tables;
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
