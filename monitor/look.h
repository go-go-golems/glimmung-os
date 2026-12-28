/* look.h — read and write another kernel's memory, by the addresses that it
 * uses itself.
 *
 * The other kernel may be broken, and its page tables too. So the monitor never
 * loads them into the processor. It follows them step by step and checks each
 * step, and a damaged entry leads to an answer, not to a fault here. */
#pragma once
#include "../boot/bootinfo.h"

/* Which physical addresses are memory: other addresses may belong to devices,
 * and there even reading can change something. */
void look_start(const struct boot_info *boot);

/* The physical address that the tables give for this one, or 0: there is none,
 * or it is no memory. */
u64 look_up(u64 tables, u64 address);
/* Copies memory from there. How many bytes could be read, from the first on. */
u64 look(u64 tables, u64 address, void *to, u64 bytes);
/* Writes one number there, whatever rights the page has. 0: it has none. */
int poke(u64 tables, u64 address, u32 value);
