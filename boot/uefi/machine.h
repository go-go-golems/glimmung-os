/* machine.h — what the loader does differently for each processor. The files are
 * x86_64.c and aarch64.c. The first three functions are in main.c. */
#pragma once
#include "../bootinfo.h"

void say(const char *format, ...);
_Noreturn void give_up(const char *why);
/* n pages below the address highest. Their contents are random. */
u64 pages(u64 n, u64 highest);
#define ANYWHERE (~0ull)
void use(struct boot_info *boot, u64 start, u64 pages, enum use what);

/* Fills in the processors, the serial port, and where devices are. */
void machine_describe(struct boot_info *draft);
/* Memory that has to be at a special place, if there is such a thing. */
void machine_reserve(struct boot_info *draft);
/* The firmware is gone. Changes to the kernel's page tables and jumps to entry.
 * from and to are the memory that the loader has written for the kernel. */
_Noreturn void machine_enter(const struct boot_info *boot, u64 record, u64 entry,
                             u64 from, u64 to);
