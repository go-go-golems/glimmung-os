/* traps_text.c — a trap for people, in the words of ../x86_64/traps_text.c. */
#include "../../boot/bootinfo.h"
#include "traps.h"

static const char *name_of(u64 vector) {
    switch (vector) {
    case TRAP_BREAKPOINT: return "breakpoint";
    case TRAP_INVALID: return "invalid instruction";
    case TRAP_NOT_ALLOWED: return "instruction that is not allowed here";
    case TRAP_PAGE_FAULT: return "page fault";
    case TRAP_ALIGNMENT: return "alignment check";
    case TRAP_MACHINE_CHECK: return "machine check";
    }
    return vector < 32 ? "unknown exception" : "interrupt nobody asked for";
}

void trap_text(struct text *out, const struct trap *t, u64 address) {
    enum { WRITE = 1 << 6, NO_RIGHT = 0x0c };
    u32 class = trap_class(t);
    put(out, "%s at %llx", name_of(t->vector), t->pc);
    if (t->vector != TRAP_PAGE_FAULT) {
        put(out, ", ESR %llx", t->esr);
        return;
    }
    put(out, ": %s %llx, %s",
        class == 0x20 || class == 0x21 ? "running"
        : t->esr & WRITE               ? "writing to"
                                       : "reading",
        address,
        (t->esr & 0x3c) == NO_RIGHT ? "which this page does not allow"
                                    : "where nothing is mapped");
    if (address / PAGE == STACK_TOP / PAGE - STACK_PAGES - 1)
        put(out, ": the stack is full");
}

void trap_registers(struct text *out, const struct trap *t, const char *who) {
    for (u32 i = 0; i < 31; i++) {
        if (i % 4 == 0) put(out, "\n%s:", who);
        put(out, " x%-2u %016llx", i, t->x[i]);
    }
    put(out, " sp  %016llx\n%s: pstate %llx esr %llx", t->sp, who, t->pstate,
        t->esr);
}
