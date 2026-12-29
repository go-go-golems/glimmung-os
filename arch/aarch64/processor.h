/* processor.h — see ../processor.h */
#pragma once
#include "../../lib/base/base.h"

/* The system control register, SCTLR_EL1, as a whole:
 *   0x30d00800  bits that have to be 1 (some have got a meaning since)
 *   1 page tables on, 4 and 0x1000 caches for data and instructions on,
 *   8 and 0x10 SP has to be a multiple of 16, for kernel and programs,
 *   0x10000 and 0x40000 a program may execute WFI and WFE,
 *   0x80000 what can be written cannot be run.
 * boot/virt/entry.S and monitor/observer/entry.S have the same number. */
#define SYSTEM_CONTROL 0x30dd181d

struct boot_info;
void processor_start(u64 tables, u32 i);
/* TCR_EL1 for both roots, with physical addresses as large as this processor has. */
u64 translation_control(void);
/* SYSTEM_CONTROL without its last rule. For the moments in which code lies on pages
 * that can be written: the loader's, and the firmware's. */
#define SYSTEM_CONTROL_LOOSE (SYSTEM_CONTROL & ~0x80000)
void processor_for_firmware(u64 tables);
void tables_use(u64 tables);
_Noreturn void call_on(void *stack, void (*function)(void));

void processor_with_fractions(void);
enum { FRACTIONS = 528 }; /* 32 registers of 16 bytes, and two for control */
void fractions_save(void *to);
void fractions_load(const void *from);

int processor_begin(const struct boot_info *boot, u32 i, u64 stack,
                    void (*main)(u64));
void send_interrupt(u32 processor, u32 trap);

_Noreturn void processor_reset(void);
