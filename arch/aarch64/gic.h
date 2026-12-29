/* gic.h — the interrupt controller, a GICv3. It has one part for the machine, and
 * one for each processor. */
#pragma once
#include "../../lib/base/base.h"
#include "traps.h"

/* The interrupts that one processor sends to another: "look what there is to do", the
 * signal of hold.h, and one that stands for a device (monitor/share.c). */
enum { MAIL = 1, HOLD = 2, AS_DEVICE = 3 };

u64 counter_hz(void);
/* 0: it does not behave as expected. Processor 0 comes first. */
int gic_start(u32 processor);
/* Takes the interrupt that has just come, and says which trap it is. It counts as
 * being served until alarm_taken(). */
u64 gic_take(const struct trap *t);
/* The trials want to see each one, too, before it is served. Usually 0. */
extern void (*interrupt_watcher)(const struct trap *t, u32 id);

/* The physical address of this processor's own part of the GIC, or 0. */
u64 gic_part_of(u32 processor);
void signal_cpu(u32 processor);
int signal_pending(void); /* for this processor, also while it is masked */
