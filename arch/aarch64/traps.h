/* traps.S saves integer state before touching the interrupted stack.
 * The nucleus is compiled with -mgeneral-regs-only. No user contexts yet. */
#pragma once
#include "../../lib/base/base.h"

struct trap {
    u64 x[31], sp;
    u64 pc, pstate, esr, far;
    u64 vector, cpu;
};
extern struct trap last_trap[2];

void exception(struct trap *frame);
void trial_null(void);
void trial_constant(void);
void trial_data(void);
void trial_undefined(void);
void trial_stack(void);
void trial_otherbrk(void);
