#pragma once
#include "../../lib/base/base.h"

static inline u64 ticks_and_processor(u32 *id) {
    u64 ticks;
    *id = 0;   /* one CPU, dense index, not an MPIDR */
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(ticks) :: "memory");
    return ticks;
}

void serial_write(const char *s, size_t n);
struct board {
    u64 uart, ram, bytes;
    int hang, leak, tidy, hvc;
};
int read_virt(const u8 *dt, struct board *board);
