/* One transitional low block and the final 48-bit upper address space.
 * This function runs at the load address before enabling translation. */
#include "tables.h"

extern u8 __ro[], __rw[], __stack_bottom[], __stack1_top[], __stack_top[];
u64 make_tables(void);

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
        if (p != board.dt_block && p != board.kept)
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
    return (u64)tables;
}
