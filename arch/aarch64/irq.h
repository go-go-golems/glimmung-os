#pragma once
#include "traps.h"

/* The high bit here distinguishes an IRQ identifier from an ESR class
 * in the second argument of EVENT_TRAP. */
enum { IRQ_TAG = 0x10000, MAIL = 1 };
u64 counter_hz(void);
int gic_start(u32 cpu);
void handle_irq(struct trap *frame);
void trial_timer(void);

static inline void irq_on(void) {
    __asm__ volatile("msr daifclr, #2; isb" ::: "memory");
}
static inline void irq_off(void) {
    __asm__ volatile("msr daifset, #2; isb" ::: "memory");
}

void signal_cpu(u32 slot);
int signal_pending(void);
u32 received(u32 slot);
