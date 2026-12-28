/* guard.c — see guard.h */
#include "guard.h"

u64 guard_stack; /* 0: nobody is guarded */
extern const u8 guard_failed[];

int guard_catches(struct trap *t) {
    enum { FLAGS = 1 << 1 }; /* always 1; interrupts off, copy upwards */
    if (!guard_stack || t->vector == TRAP_MACHINE_CHECK) return 0;
    t->rip = (u64)guard_failed;
    t->rsp = guard_stack;
    t->flags = FLAGS;
    return 1;
}
