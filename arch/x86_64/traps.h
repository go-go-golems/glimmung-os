/* traps.h — what the processor does when an instruction cannot be completed,
 * or when something from outside interrupts it: it calls one of 256 functions.
 * All of ours lead to one function in C.
 *
 * The first 32 numbers belong to the processor (Intel SDM volume 3A, table
 * 7-1). */
#pragma once
#include "../../lib/base/base.h"

enum {
    TRAP_BREAKPOINT = 3,
    TRAP_DOUBLE_FAULT = 8,
    TRAP_PAGE_FAULT = 14,
    TRAP_MACHINE_CHECK = 18,
    TRAP_NMI = 2,
    TRAPS = 256
};

/* Bits of the error code of a page fault (section 5.7) */
enum {
    PAGE_WAS_PRESENT = 1, /* so its rights were the problem */
    PAGE_WRITE = 2,
    PAGE_FROM_USER = 4,
    PAGE_RUN = 16
};

/* The interrupted program's registers, as traps.S puts them on the stack. From
 * rip on, the processor has written them itself. */
struct trap {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rbp, rdi, rsi, rdx, rcx, rbx, rax;
    u64 vector, error;
    u64 rip, cs, flags, rsp, ss;
};

/* The kernel provides this one. If it returns, the interrupted program goes on
 * with the registers in *t. */
void trap(struct trap *t);

/* Tells the processor about the 256 functions. */
void traps_start(void);
