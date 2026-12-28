/* cpu.h — see ../cpu.h. The names of registers and instructions are those of the
 * "Arm Architecture Reference Manual for A-profile". */
#pragma once
#include "../../lib/base/base.h"

/* The virtual counter. ISB keeps the reading behind earlier instructions. */
static inline u64 ticks(void) {
    u64 t;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t)::"memory");
    return t;
}

/* The processor only knows its affinity, a number with gaps. The boot record has
 * the numbers 0, 1, 2 … instead (board.h). */
u32 this_processor(void);
static inline u64 ticks_and_processor(u32 *processor) {
    *processor = this_processor();
    return ticks();
}

static inline void relax(void) { __asm__ volatile("yield"); }
static inline void wait_ticks(u64 n) {
    for (u64 start = ticks(); ticks() - start < n;) relax();
}

static inline void interrupts_off(void) {
    __asm__ volatile("msr daifset, #2" ::: "memory");
}
static inline void interrupts_on(void) {
    __asm__ volatile("msr daifclr, #2; isb" ::: "memory");
}
static inline void everybody_sees(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}
static inline void to_memory(const void *address) {
    __asm__ volatile("dc cvac, %0; dsb sy" ::"r"(address) : "memory");
}

/* An instruction is fetched through another cache than data. So the data has to
 * leave its cache first, and then the other one has to forget what it has, for
 * all processors. QEMU has no caches and works without this. */
static inline void code_ready(const void *from, u64 bytes) {
    u64 kind;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(kind));
    u64 line = 4ull << (kind >> 16 & 15);
    for (u64 at = (u64)from / line * line; at < (u64)from + bytes; at += line)
        __asm__ volatile("dc cvau, %0" ::"r"(at) : "memory");
    __asm__ volatile("dsb ish; ic ialluis; dsb ish; isb" ::: "memory");
}

/* Whoever looks on from outside may copy our memory from now on: `terminal` is 1. */
_Noreturn void stop_here(void);
_Noreturn void wait_here(void); /* the same without saying so */
extern u64 terminal;

enum { ELF_MACHINE = 183 };
#define MACHINE_NAME "AArch64"
#define FIRMWARE_CALL /* it calls functions as we do */
