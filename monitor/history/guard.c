/* guard.c — see guard.h */
#include "guard.h"

u64 guard_stack; /* 0: nobody is guarded */
extern const u8 guard_failed[];

int guard_catches(struct trap *t) {
    if (!guard_stack || t->vector == TRAP_MACHINE_CHECK) return 0;
    trap_goes_to(t, (u64)guard_failed, guard_stack);
    return 1;
}
