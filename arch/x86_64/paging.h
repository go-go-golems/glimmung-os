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

/* A right is the bit that stands for it, so there is nothing to translate. */
#define LENT (1ull << 9) /* the processor leaves this one to us */
enum { ONE_ROOT = 1 };
static inline u64 page_entry(u64 physical, u64 rights) {
    return physical | rights | PRESENT;
}
static inline u64 large_entry(u64 physical, u64 rights) {
    return physical | rights | PRESENT | LARGE;
}
/* The last entry decides about the rights. Only whether programs may come here at
 * all has to be allowed in each: user is MAP_USER or 0. */
static inline u64 table_entry(u64 physical, u64 user) {
    return physical | user | MAP_WRITE | PRESENT;
}
static inline u64 entry_rights(u64 entry) {
    return entry & PRESENT ? entry & ~ENTRY_ADDRESS : 0;
}
static inline int entry_is_large(u64 entry) { return (entry & LARGE) != 0; }
/* it looks for a missing entry again at each use */
static inline void tables_changed(void) {}
