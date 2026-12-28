#pragma once
#include "../../boot/bootinfo.h"

static inline u64 ticks(void) {
    u64 t;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t) :: "memory");
    return t;
}

void serial_write(const char *s, size_t n);
_Noreturn void wait_here(void);
_Noreturn void finish_run(void);
_Noreturn void stop_here(void);
_Noreturn void trial_hang(void);
void trial_breakpoint(void);
void trial_double(void);

enum { RAM = 0x40000000, RAM_END = 0x50000000, LOAD = RAM + 0x80000,
       BLOCK = 1 << 21, TABLES = 11 };
struct board {
    u64 uart, ram, bytes, dt_block, kept;
    u64 gicd, gicr, redist_bytes, mpidr[2];
    u32 cpus, ppi;
    int hvc;
    char trial[24];
};

int read_virt(const u8 *dt, struct board *board);
extern u8 _start[], __ro[], __rw[];
extern u8 __stack_bottom[], __stack1_top[], __stack_top[];
extern u64 tables[TABLES][512];
extern struct board board;
u64 make_tables(void);
void use_tables(void);
void trial_smp(void);
void trial_masked(void);

/* The lab accepts one contiguous region of GICv3 redistributors. */
enum { RD_SIZE = 0x20000, SGI_OFFSET = 0x10000 };
static inline u64 affinity(void) {
    u64 id;
    __asm__ volatile("mrs %0,mpidr_el1" : "=r"(id));
    return id & 0xff00ffffffull;
}

static inline u32 slot_number(void) {
    return affinity() == board.mpidr[0] ? 0 : 1;
}

static inline u64 ticks_and_processor(u32 *id) {
    *id = slot_number();
    return ticks();
}
