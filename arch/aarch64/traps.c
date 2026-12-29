/* traps.c — see traps.h. */
#include "traps.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"
#include "../../lib/kernel/stop.h"
#include "cpu.h"
#include "gic.h"
#include "hold.h"

_Static_assert(sizeof(struct trap) == 320 && offsetof(struct trap, sp) == 248 &&
                   offsetof(struct trap, pc) == 256 &&
                   offsetof(struct trap, esr) == 272 &&
                   offsetof(struct trap, slot) == 288,
               "as in traps.S");

u8 exception_stacks[PROCESSORS][16384] __attribute__((aligned(PAGE)));
u8 last_stack[4096] __attribute__((aligned(16)));
struct trap last_trap[PROCESSORS];

/* The classes are in the manual at ESR_EL1, field EC. */
static u64 number_of(const struct trap *t) {
    enum { SYNCHRONOUS, INTERRUPT, FAST_INTERRUPT, SYSTEM_ERROR };
    if (t->slot % 4 == INTERRUPT) return gic_take(t);
    /* It can come late, when nobody wants us any more. */
    if (t->slot % 4 == FAST_INTERRUPT)
        return hold_take() && the_stop.wanted ? TRAP_NMI : TRAP_SPURIOUS;
    if (t->slot % 4 != SYNCHRONOUS) return TRAP_MACHINE_CHECK;
    switch (trap_class(t)) {
    case 0x00: case 0x0e: return TRAP_INVALID;
    case 0x15: return t->slot == 8 ? TRAP_CALL : TRAP_INVALID;
    case 0x20: case 0x21: case 0x24: case 0x25: /* running, and data */
        switch (t->esr & 63) { /* the lowest bits say what went wrong */
        case 0x21: return TRAP_ALIGNMENT;
        case 0x10: case 0x14: case 0x15: case 0x16: case 0x17:
            return TRAP_MACHINE_CHECK; /* the memory did not answer */
        }
        return TRAP_PAGE_FAULT;
    case 0x22: case 0x26: return TRAP_ALIGNMENT;
    /* BRK with our number. The compiler puts one with another number where it
     * believes that nobody comes. That is a mistake and no breakpoint. */
    case 0x3c: return (t->esr & 0xffff) == 0x47 ? TRAP_BREAKPOINT : TRAP_INVALID;
    }
    return TRAP_NOT_ALLOWED;
}

void kernel_interrupted(struct trap *t) {
    t->cpu = this_processor();
    t->vector = number_of(t);
    t->unused = 0;
    last_trap[t->cpu] = *t;
    /* The other processor has executed the breakpoint when it tells us. This one
     * points to it, and would execute it for ever. */
    if (t->vector == TRAP_BREAKPOINT) t->pc += 4;
    trap(t);
}

_Noreturn void program_interrupted(struct trap *t) {
    t->cpu = this_processor();
    t->vector = number_of(t);
    if (t->slot == 10) { /* the FIQ: this is not about the program */
        trap(t);
        program_goes_on(t);
    }
    hold_allowed();
    program_stopped(t);
}

/* The stack for traps was in use already. There is little left to rely on. */
_Noreturn void nested_fault(u64 pc, u64 esr, u64 far) {
    log("%s: a second fault at %llx during the first one, class %x, address "
        "%llx\n", kernel_name, pc, (u32)esr >> 26, far);
    stop_here();
}

void traps_save_to(u32 i, struct trap *t, u64 stack) {
    (void)i;
    *(u64 *)(t + 1) = stack;
}

/* All other bits are 0: a program of 64 bits, with interrupts on. The processor
 * wants a multiple of 16 in SP. */
void program_begins(struct trap *t, u64 entry, u64 stack, u64 argument) {
    *t = (struct trap){ .x = { argument }, .sp = stack / 16 * 16, .pc = entry };
}
