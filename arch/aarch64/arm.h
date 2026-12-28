#pragma once
#include "../../boot/bootinfo.h"

static inline u64 ticks(void) {
    u64 t;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t) :: "memory");
    return t;
}

static inline u64 ticks_and_processor(u32 *id) {
    *id = 0;   /* one CPU, dense index, not an MPIDR */
    return ticks();
}

void serial_write(const char *s, size_t n);
_Noreturn void wait_here(void);
_Noreturn void stop_here(void);
_Noreturn void trial_hang(void);
void trial_breakpoint(void);
void trial_double(void);

enum { RAM = 0x40000000, RAM_END = 0x50000000, LOAD = RAM + 0x80000,
       BLOCK = 1 << 21, TABLES = 10 };
struct board {
    u64 uart, ram, bytes, dt_block;
    int hvc;
    char trial[24];
};

int read_virt(const u8 *dt, struct board *board);
extern u8 _start[], __ro[], __rw[], __stack_bottom[], __stack_top[];
extern u64 tables[TABLES][512];
extern struct board board;
u64 make_tables(void);
