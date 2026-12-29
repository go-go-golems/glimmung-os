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
    TRAP_ALARM = 0x40, /* alarm.h */
    TRAP_LOOK = 0x41,  /* another processor has something for this one */
    TRAP_DEVICE = 0x50, /* and those behind it: interrupts of devices */
    DEVICES = 16,
    TRAP_SPURIOUS = 0xff, /* the APIC has changed its mind */
    TRAP_CALL = 0x80, /* a program wants something: int $0x80 */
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

static inline u64 trap_at(const struct trap *t) { return t->rip; }
static inline u64 trap_stack(const struct trap *t) { return t->rsp; }
/* where the last function has saved its caller's RBP, and beside it the address
 * to return to */
/* Afterwards it goes on there, with interrupts off. */
static inline void trap_goes_to(struct trap *t, u64 code, u64 stack) {
    enum { FLAGS = 1 << 1 }; /* always 1; copy upwards */
    t->rip = code, t->rsp = stack, t->flags = FLAGS;
}
static inline u64 trap_frame(const struct trap *t) { return t->rbp; }
/* At once: the next fault of a page writes another address there. */
static inline u64 trap_address(const struct trap *t) {
    u64 v;
    __asm__ volatile("mov %%cr2, %0" : "=r"(v));
    return t->vector == TRAP_PAGE_FAULT || t->vector == TRAP_DOUBLE_FAULT ? v
                                                                          : 0;
}
/* It failed at the first instruction of a function that is not there. Then the
 * address to return to is not saved in the chain yet, but here. Or 0. */
static inline u64 trap_return(const struct trap *t, u64 bottom, u64 top) {
    return t->vector == TRAP_PAGE_FAULT && t->error & PAGE_RUN &&
                   t->rsp >= bottom && t->rsp < top
               ? *(const u64 *)t->rsp
               : 0;
}
/* "page fault at …: writing to …", without an end of line */
void trap_text(struct text *out, const struct trap *t, u64 address);
/* all registers, in lines that begin with who */
void trap_registers(struct text *out, const struct trap *t, const char *who);

/* The kernel provides this one. If it returns, the interrupted program goes on
 * with the registers in *t. */
void trap(struct trap *t);

/* Tells this processor, number i of this kernel, about the 256 functions. Each
 * processor has tables and stacks of its own for them. */
enum { PROCESSORS = 16 };
void traps_start(u32 i);

/* ---- programs ----
 *
 * When a program is interrupted, for whatever reason, its registers go directly
 * into the structure that was named last here. It has to begin at a multiple of
 * 16, because the processor rounds its end down to one (section 7.14.2). Behind it
 * there has to be room for one more number, the stack of this processor. */
void traps_save_to(u32 i, struct trap *t, u64 stack);
/* Then this is called, on an empty stack. It must not return. A kernel without
 * programs has none. */
_Noreturn void program_stopped(struct trap *t) __attribute__((weak));
/* An interrupt of a device, also while no program runs. */
void interrupt_while_idle(u32 trap) __attribute__((weak));
/* The registers of a program before its first instruction. */
void program_begins(struct trap *t, u64 entry, u64 stack, u64 argument);
/* Goes on with the program that has these registers. */
_Noreturn void program_goes_on(const struct trap *t);

/* ---- the tables that the processor reads at a trap. The monitor looks at
 * those of the nucleus before it interrupts it. ---- */
struct gate { /* an entry of the interrupt descriptor table, "idt" */
    u16 address_low, segment;
    u8 own_stack, kind;
    u16 address_middle;
    u32 address_high, unused;
};
enum { TRAP_ENTRY = 16 }; /* bytes of code for each of the 256 functions */
/* The entry for this trap, if the functions begin at entries. */
struct gate trap_gate(u32 trap, u64 entries);

enum { KERNEL_CODE = 0x08, KERNEL_DATA = 0x10, TASK_STATE = 0x18 };
/* for programs; the lowest two bits are the level that they run at */
enum { PROGRAM_DATA = 0x28 | 3, PROGRAM_CODE = 0x30 | 3 };
/* the entry at KERNEL_CODE in the global descriptor table, "gdt". The processor
 * sets the second constant in it as soon as it uses the segment. */
#define CODE_SEGMENT 0x00af9a000000ffffull
#define SEGMENT_USED (1ull << 40)

struct __attribute__((packed)) task_state { /* "tss" */
    u32 unused;
    u64 stack_from_user[3], unused2, own_stack[7], unused3;
    u16 unused4, port_rights;
};
enum { OWN_STACK = 8192, NMI_STACK = 2 }; /* its number, from 1 on */
