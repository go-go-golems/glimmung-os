/* interrupt.h — something outside of the programs calls. Whoever has a handle
 * for it can wait for that like for a message. Several calls before anybody has
 * looked are one: so after each, look at the device until there is nothing new.
 * */
#pragma once
#include "../execution/process.h"

/* the handle of its interrupt number i (TRAP_DEVICE + i) for this process */
i64 interrupt_open(struct process *p, u32 i);
/* one without a device, and causing it */
i64 signal_create(struct process *p);
void signal_send(struct object *o);
void interrupt_came(u32 trap); /* with the lock */
/* a handle of an interrupt that has come since the last time, or 0 */
i64 interrupt_has(struct process *p);
