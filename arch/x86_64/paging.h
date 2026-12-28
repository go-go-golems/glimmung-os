/* paging.h — an entry of a page table (Intel SDM volume 3A, section 5.5).
 *
 * An address is translated in four steps. Each step takes 9 bits of it as an
 * index into a table of 512 entries, and the entry holds the physical address
 * of the next table. An entry of the third table can also end the translation
 * early and stand for 2 MiB at once. */
#pragma once
#include "../../lib/base/base.h"

#define PRESENT (1ull << 0)
#define MAP_WRITE (1ull << 1)
#define MAP_USER (1ull << 2) /* programs may use it, too */
/* a device's registers: every access goes there at once, and in order */
#define MAP_DEVICE (3ull << 3)
#define LARGE (1ull << 7)
#define MAP_NO_RUN (1ull << 63)
#define ENTRY_ADDRESS 0x000ffffffffff000ull

enum { TABLE_ENTRIES = 512, LARGE_PAGE = 1 << 21 };
/* by how many bits an address is shifted to get the index into the first and
 * into the last table */
enum { FIRST_SHIFT = 39, LARGE_SHIFT = 21, LAST_SHIFT = 12, SHIFT_STEP = 9 };
