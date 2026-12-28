/* stop.h — hold all processors of a kernel for a moment, so that somebody can
 * look at them and at memory that does not change meanwhile.
 *
 * Whoever wants that sets the_stop.wanted and sends each processor a
 * non-maskable interrupt, which arrives even in a loop with interrupts off. The
 * processor writes down its registers, says so, and waits until wanted is 0. */
#pragma once
#include "../../arch/x86_64/traps.h"
#include "../../boot/bootinfo.h"

enum processor_state {
    NOT_OURS, /* it has not come to this kernel yet: do not interrupt it */
    RUNNING,
    STOPPED /* its registers are valid */
};

struct processor {
    u32 state, unused;
    struct trap registers;
};

struct stop {
    u32 wanted, unused;
    struct processor processors[64]; /* in the order of the boot record */
};
extern struct stop the_stop;

/* This processor can be interrupted from now on. */
void stop_ready(const struct boot_info *boot);
/* The handler: returns when somebody has set wanted to 0. */
void stop_wait(const struct trap *t);
