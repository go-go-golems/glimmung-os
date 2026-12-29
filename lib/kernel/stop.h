/* stop.h — hold all processors of a kernel for a moment, so that somebody can
 * look at them and at memory that does not change meanwhile.
 *
 * Whoever wants that sets the_stop.wanted and sends each processor the signal of
 * arch/hold.h, which arrives even in a loop with interrupts off. The processor
 * writes down its registers, says so, and waits until wanted is something else. */
#pragma once
#include "../../arch/traps.h"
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

enum wanted {
    GO_ON,
    HOLD_STILL,
    LEAVE /* switch yourself off. Another kernel gets your place */
};

struct stop {
    u32 wanted, unused;
    struct processor processors[64]; /* in the order of the boot record */
};
extern struct stop the_stop;

/* This processor can be interrupted from now on. */
void stop_ready(const struct boot_info *boot);
/* The handler: returns when somebody has set wanted to GO_ON. */
void stop_wait(const struct trap *t);
