/* launch.h — start another processor and lead it into a kernel, ours or another one.
 * Its first instructions are in boot/uefi/aarch64/start.S. */
#pragma once
#include "../../boot/bootinfo.h"

struct order { /* start.S knows these places */
    u64 low, high;       /* the roots of the kernel that it goes to */
    u64 control, stack;  /* TCR, SP */
    u64 entry, argument; /* a function of this kernel and its argument, or: */
    u64 arrived;         /* it has read all of this */
    u64 another;         /* 1: entry is the first instruction of another kernel */
};

/* The processor has to be off. 1 as soon as it is on its way, 0 if it does not
 * answer. Two processors must not be launched at the same time. */
int processor_launch(const struct boot_info *ours, u32 processor,
                     const struct order *o);
