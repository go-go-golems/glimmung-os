/* processor.h — put the processor into the state that a kernel relies on. */
#pragma once
#include "../../lib/base/base.h"

/* Changes to the page tables at this physical address, sets every control
 * register to a value of ours, whatever was in it before, and has traps
 * reported to us (traps.h). */
void processor_start(u64 tables, u32 i);

/* Changes to page tables that map the firmware's functions, and to the settings
 * that the firmware expects when a kernel calls it (UEFI 2.10, 2.3.4). */
void processor_for_firmware(u64 tables);

/* Shows this processor other tables. What it remembers of the ones before is
 * forgotten. */
void tables_use(u64 tables);

/* Goes on in this function, on another stack that ends here. */
_Noreturn void call_on(void *stack, void (*function)(void));

/* From now on this processor calculates with fractions, too (SSE). Whoever
 * interrupts such a program has to save more registers than traps.S does. */
void processor_with_fractions(void);
/* The registers for them: 512 bytes that begin at a multiple of 16. */
enum { FRACTIONS = 512 };
void fractions_save(void *to);
void fractions_load(const void *from);

/* Starts processor i of the boot record. It calls main(i) on this stack, with
 * interrupts off. 0: it does not answer. Only one at a time. */
struct boot_info;
int processor_begin(const struct boot_info *boot, u32 i, u64 stack,
                    void (*main)(u64));
/* An ordinary interrupt for the processor with this number. It waits until it
 * allows them. */
void send_interrupt(u32 processor, u32 trap);

/* Restarts the machine without anybody's help. */
_Noreturn void processor_reset(void);
