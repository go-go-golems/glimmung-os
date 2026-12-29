/* psci.h — the "Power State Coordination Interface": how a kernel asks what is
 * below it, a firmware or a simulator, to start a processor or to restart the
 * machine. The firmware says with which of two instructions. */
#pragma once
#include "../../lib/base/base.h"
#include "board.h"

static inline int psci(u64 what, u64 a, u64 b, u64 c) {
    register u64 x0 __asm__("x0") = what;
    register u64 x1 __asm__("x1") = a;
    register u64 x2 __asm__("x2") = b;
    register u64 x3 __asm__("x3") = c;
#define CONDUIT(instruction) \
    __asm__ volatile("dsb sy; " instruction " #0" \
                     : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) \
                     :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", \
                        "x12", "x13", "x14", "x15", "x16", "x17", "cc", \
                        "memory")
    if (board.hvc)
        CONDUIT("hvc");
    else
        CONDUIT("smc");
#undef CONDUIT
    return (int)x0;
}
/* CPU_ON: it begins at this physical address, with argument in x0 and without
 * page tables. 0: it does. */
static inline int cpu_on(u64 affinity, u64 entry, u64 argument) {
    return psci(0xc4000003, affinity, entry, argument);
}
/* AFFINITY_INFO: 1 if the processor is off, and has nothing in its caches */
static inline int cpu_is_off(u64 affinity) {
    return psci(0xc4000004, affinity, 0, 0) == 1;
}
