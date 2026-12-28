/* cpu.h — single instructions of the processor that C has no words for. */
#pragma once
#include "../../lib/base/base.h"

static inline void out8(u16 port, u8 v) {
    __asm__ volatile("outb %0, %1" ::"a"(v), "Nd"(port));
}

static inline u8 in8(u16 port) {
    u8 v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

static inline u64 read_cr0(void) {
    u64 v;
    __asm__ volatile("mov %%cr0, %0" : "=r"(v));
    return v;
}
static inline void write_cr0(u64 v) {
    __asm__ volatile("mov %0, %%cr0" ::"r"(v) : "memory");
}
/* the address whose translation failed in the last page fault */
static inline u64 read_cr2(void) {
    u64 v;
    __asm__ volatile("mov %%cr2, %0" : "=r"(v));
    return v;
}
/* the physical address of the page tables in use */
static inline u64 read_cr3(void) {
    u64 v;
    __asm__ volatile("mov %%cr3, %0" : "=r"(v));
    return v;
}
static inline void write_cr3(u64 v) {
    __asm__ volatile("mov %0, %%cr3" ::"r"(v) : "memory");
}
static inline void write_cr4(u64 v) {
    __asm__ volatile("mov %0, %%cr4" ::"r"(v) : "memory");
}

static inline u64 read_msr(u32 msr) {
    u32 low, high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return (u64)high << 32 | low;
}
static inline void write_msr(u32 msr, u64 v) {
    __asm__ volatile("wrmsr" ::"c"(msr), "a"((u32)v), "d"((u32)(v >> 32))
                     : "memory");
}

struct cpuid {
    u32 a, b, c, d;
};
static inline struct cpuid cpuid(u32 leaf, u32 sub) {
    struct cpuid r;
    __asm__ volatile("cpuid"
                     : "=a"(r.a), "=b"(r.b), "=c"(r.c), "=d"(r.d)
                     : "a"(leaf), "c"(sub));
    return r;
}

/* the number of the processor that executes this */
static inline u32 this_processor(void) { return cpuid(1, 0).b >> 24; }

/* the time stamp counter. LFENCE keeps earlier instructions before it. */
static inline u64 ticks(void) {
    u32 low, high;
    __asm__ volatile("lfence; rdtsc" : "=a"(low), "=d"(high));
    return (u64)high << 32 | low;
}

/* The same, and the number that processor_start() has given to this processor.
 * CPUID would tell it as well, but in a simulator that takes 1000 times as
 * long. */
enum { PROCESSOR_NUMBER = 0xc0000103 }; /* the register for it, an MSR */
static inline u64 ticks_and_processor(u32 *processor) {
    u32 low, high;
    __asm__ volatile("rdtscp" : "=a"(low), "=d"(high), "=c"(*processor));
    return (u64)high << 32 | low;
}

static inline void interrupts_off(void) { __asm__ volatile("cli"); }
static inline void everybody_sees(void) {
    __asm__ volatile("mfence" ::: "memory");
}
static inline void to_memory(const void *address) {
    __asm__ volatile("clflush (%0)" ::"r"(address) : "memory");
}
/* this processor notices by itself when code changes */
static inline void code_ready(const void *from, u64 bytes) {
    (void)from, (void)bytes;
}

static inline void relax(void) { __asm__ volatile("pause"); }
/* the boot record says how many ticks a millisecond has */
static inline void wait_ticks(u64 n) {
    for (u64 start = ticks(); ticks() - start < n;) relax();
}

#define FIRMWARE_CALL __attribute__((ms_abi)) /* Microsoft's convention */

_Noreturn static inline void stop_here(void) {
    for (;;) __asm__ volatile("cli; hlt");
}

enum { ELF_MACHINE = 62 };
#define MACHINE_NAME "x86-64"
