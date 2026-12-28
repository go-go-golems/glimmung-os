/* alarm.h — see ../alarm.h. The alarm is the virtual timer of the processor, and
 * its interrupt comes through the GIC (gic.h). */
#pragma once
#include "../../lib/base/base.h"

/* 0: the interrupt controller is not one that we know. */
int alarm_start(void);
/* At this time the processor gets trap TRAP_ALARM. ~0 means never. */
void alarm_at(u64 ticks);
/* The interrupt has come: without this, no other one does. */
void alarm_taken(void);
/* Sleeps until an interrupt comes. Interrupts are off before and afterwards. One
 * that waits already is not missed. */
void sleep_until_interrupt(void);
