/* hold.h — see ../hold.h.
 *
 * An interrupt reaches this processor in one of two ways, IRQ or FIQ, and each has
 * a bit that switches it off. All interrupts of the kernel are IRQs, and
 * interrupts_off() sets only their bit. So an FIQ arrives in between. It is off for
 * a moment only where a second trap would destroy the first one: in traps.S.
 *
 * The GIC sends interrupts of group 0 as FIQ. On a computer whose firmware runs at a
 * higher level, that group can belong to the firmware. Then hold_ready() says 0. */
#pragma once
#include "../../lib/base/base.h"

int hold_ready(void);
void hold_signal(u32 processor);
/* An FIQ has come: takes it. 1: it was this signal. */
int hold_take(void);
/* PSCI's CPU_OFF. The processor can be started again by CPU_ON. */
_Noreturn void processor_leave(void);

/* after the registers are saved, and before they are loaded */
static inline void hold_allowed(void) {
    __asm__ volatile("msr daifclr, #1" ::: "memory");
}
