/* alarm.h — one interrupt at a chosen time. Each processor has a timer for it in
 * its APIC (Intel SDM volume 3A, section 13.5.4.1, TSC-deadline mode). */
#pragma once
#include "../../lib/base/base.h"

/* 0: this processor cannot do it. */
int alarm_start(void);
/* At this time the processor is interrupted with trap TRAP_ALARM. Only the last
 * order counts, and ~0 means never. */
void alarm_at(u64 ticks);
/* The interrupt has come: without this, no other one does. */
void alarm_taken(void);
/* Sleeps until an interrupt comes. Interrupts are off before and afterwards. One
 * that waits already is not missed. */
void sleep_until_interrupt(void);
