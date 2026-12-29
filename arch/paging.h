/* paging.h — an entry of a page table. Both processors translate an address in
 * four steps of 9 bits and have pages of 4096 bytes, but they write the rights
 * differently. So the nucleus speaks of rights, and these translate:
 *
 *   page_entry(physical, rights)   an entry that ends the translation
 *   large_entry(physical, rights)  the same for 2 MiB, one table earlier
 *   table_entry(physical, user)    one that leads to the next table; user is
 *                                  MAP_USER or 0
 *   entry_rights(entry)            the rights in it; 0: nothing is there
 *   entry_is_large(entry)          it stands for 2 MiB (not for the last table)
 *   ENTRY_ADDRESS                  the bits with the physical address
 *   tables_changed()               after entries were added to tables in use
 *
 * The rights: PRESENT, MAP_WRITE, MAP_USER, MAP_DEVICE, MAP_NO_RUN, and LENT, a bit
 * that the processor leaves to us. ONE_ROOT is 1 if a program's first table also
 * has to show the nucleus, and 0 if the processor has a second root for that. */
#pragma once
#if defined(__x86_64__)
#include "x86_64/paging.h"
#elif defined(__aarch64__)
#include "aarch64/paging.h"
#else
#error "there is no arch/ folder for this processor"
#endif
