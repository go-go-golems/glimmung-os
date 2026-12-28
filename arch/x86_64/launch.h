/* launch.h — start another processor and lead it into a kernel.
 *
 * A processor begins like one from 1978: 16-bit instructions, addresses below 1
 * MiB, no page tables. The code in launch.S takes it from there to 64-bit mode.
 * It is copied into the first of the START_PAGES in the boot record. */
#pragma once
#include "../../lib/base/base.h"

struct launch {
    u64 tables; /* page tables that map low addresses to themselves */
    u64 stack, entry, argument;
};

/* Stops the processor, whatever it is doing, and starts it at l->entry with
 * l->argument in RDI. 1 as soon as it is on its way there, 0 if it does not
 * answer. Two processors must not be launched at the same time. */
int processor_launch(u32 processor, u64 start_pages, const struct launch *l,
                     u64 ticks_per_ms);

/* Stops the processor and leads it into a loop of ours, where it only waits for
 * the next launch. It needs no stack and no memory but this kernel's code.
 *
 * An INIT alone would stop it, too. But then it would not answer the firmware
 * either, which sometimes calls all processors together, and the machine could
 * hang (devloop, kernel/smp.c, smp_stop_aps). tables are page tables that map
 * low addresses to themselves, and this kernel's code. */
int processor_park(u32 processor, u64 start_pages, u64 tables,
                   u64 ticks_per_ms);
