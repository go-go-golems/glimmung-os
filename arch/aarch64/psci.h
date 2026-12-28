#pragma once
#include "arm.h"

static inline int cpu_on(u64 id, u64 entry, u64 arg) {
    /* PSCI 64-bit CPU_ON via the HVC conduit required by read_virt. */
    register u64 fn __asm__("x0") = 0xc4000003;
    register u64 target __asm__("x1") = id;
    register u64 pc __asm__("x2") = entry;
    register u64 context __asm__("x3") = arg;
    __asm__ volatile("dsb sy; hvc #0"
        : "+r"(fn), "+r"(target), "+r"(pc), "+r"(context)
        :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12",
           "x13", "x14", "x15", "x16", "x17", "cc", "memory");
    return (int)fn;
}
