/* traps.h — see ../traps.h.
 *
 * The processor does not number its traps like the one of the other folder. It
 * jumps to one of 16 places, and a register (ESR) has the reason. traps.c makes
 * one of these numbers of it. They are those of x86-64, so that a program's report
 * and an event mean the same on both. The original values are in the trap. */
#pragma once
#include "../../lib/base/base.h"

enum {
    TRAP_NMI = 2, /* an FIQ, see hold.h */
    TRAP_BREAKPOINT = 3,
    TRAP_INVALID = 6, /* no such instruction */
    TRAP_DOUBLE_FAULT = 8, /* never: see nested_fault() in traps.c */
    TRAP_NOT_ALLOWED = 13,
    TRAP_PAGE_FAULT = 14,
    TRAP_ALIGNMENT = 17,
    TRAP_MACHINE_CHECK = 18,
    TRAP_ALARM = 0x40,
    TRAP_LOOK = 0x41,
    TRAP_DEVICE = 0x50,
    DEVICES = 16,
    TRAP_UNKNOWN = 0x70, /* an interrupt that nobody has asked for */
    TRAP_CALL = 0x80,
    TRAP_SPURIOUS = 0xff
};
enum { PROCESSORS = 4 };

/* As traps.S writes it. It knows these places as numbers. */
struct trap {
    u64 x[31], sp;
    u64 pc, pstate, esr, far;
    u64 slot; /* which of the 16 places: 4 and 5 kernel, 8 and 9 program */
    u64 cpu, vector, unused;
};

static inline u64 trap_at(const struct trap *t) { return t->pc; }
static inline u64 trap_stack(const struct trap *t) { return t->sp; }
/* Afterwards it goes on there, in the kernel and with interrupts off. */
static inline void trap_goes_to(struct trap *t, u64 code, u64 stack) {
    t->pc = code, t->sp = stack, t->pstate = 0x3c5;
}
static inline u64 trap_frame(const struct trap *t) { return t->x[29]; }
/* bit 10 of ESR: the processor does not know the address */
static inline u64 trap_address(const struct trap *t) {
    return t->vector == TRAP_PAGE_FAULT && !(t->esr & 1 << 10) ? t->far : 0;
}
static inline u32 trap_class(const struct trap *t) {
    return (u32)t->esr >> 26;
}
/* The kernel jumped to something that is no code. The address to return to is
 * still in the register for it. */
static inline u64 trap_return(const struct trap *t, u64 bottom, u64 top) {
    (void)bottom, (void)top;
    return t->vector == TRAP_PAGE_FAULT && trap_class(t) == 0x21 ? t->x[30] : 0;
}
void trap_text(struct text *out, const struct trap *t, u64 address);
void trap_registers(struct text *out, const struct trap *t, const char *who);

/* If it returns, the kernel goes on with the registers in *t. */
void trap(struct trap *t);

/* When a program is interrupted, its registers go directly into the structure
 * named here. Behind it there has to be room for one more number: the stack on
 * which this processor then goes on. */
void traps_save_to(u32 i, struct trap *t, u64 stack);
_Noreturn void program_stopped(struct trap *t) __attribute__((weak));
void interrupt_while_idle(u32 trap) __attribute__((weak));
void program_begins(struct trap *t, u64 entry, u64 stack, u64 argument);
_Noreturn void program_goes_on(const struct trap *t);

/* the last one that each processor has had in this kernel, for who looks on */
extern struct trap last_trap[PROCESSORS];
extern u8 exception_stacks[PROCESSORS][16384];
