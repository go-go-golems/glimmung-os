/* apic.h — messages from one processor to another. Each processor has a small
 * device for them beside it, the local APIC, and its number is the processor's
 * address (Intel SDM volume 3A, chapter 13). */
#pragma once
#include "../../lib/base/base.h"

/* Before this processor sends anything. 0: it has an APIC that is too old. */
int apic_start(void);

/* All three work even if the other processor has switched its interrupts off.
 *
 * It stops whatever it does and forgets where it was. It then waits for a start
 * message and hears nothing else. */
void send_init(u32 processor);
/* It begins at this physical address, a page below 1 MiB, in 16-bit mode. A
 * processor that is not waiting ignores the message. */
void send_start(u32 processor, u64 page);
/* It is interrupted with trap TRAP_NMI. */
void send_nmi(u32 processor);
/* An ordinary interrupt. This one waits until it allows them. */
void send_interrupt(u32 processor, u32 trap);
