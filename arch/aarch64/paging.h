/* paging.h — see ../paging.h, and in the manual "VMSAv8-64 translation table
 * format descriptors", for pages of 4096 bytes.
 *
 * Two roots are in use at the same time: TTBR1 for addresses that begin with ones,
 * the kernel's, and TTBR0 for those that begin with zeros, the program's. */
#pragma once
#include "../../lib/base/base.h"

#define PRESENT (1ull << 0)
#define MAP_WRITE (1ull << 1)
#define MAP_USER (1ull << 2)
#define MAP_DEVICE (1ull << 3)
#define MAP_NO_RUN (1ull << 4)
#define LENT (1ull << 5)
#define ENTRY_ADDRESS 0x0000fffffffff000ull

enum { TABLE_ENTRIES = 512, LARGE_PAGE = 1 << 21 };
enum { FIRST_SHIFT = 39, LARGE_SHIFT = 21, LAST_SHIFT = 12, SHIFT_STEP = 9 };
enum { ONE_ROOT = 0 };

/* ---- the bits of an entry ---- */
#define PTE_PAGE 3ull  /* a page in the last table, or another table */
#define PTE_BLOCK 1ull /* 2 MiB */
/* The attributes of memory are number 0 or 1 of a list that is in a register
 * (MAIR, see processor.c). 0 is for devices, 1 for memory with caches. */
#define PTE_MEMORY (1ull << 2)
#define PTE_FOR_USER (1ull << 6)
#define PTE_READ_ONLY (1ull << 7)
#define PTE_SHARED (3ull << 8)       /* the processors' caches agree on it */
#define PTE_USED (1ull << 10)        /* without it the first use is a fault */
#define PTE_ONE_SPACE (1ull << 11)   /* not the same in every space */
#define PTE_NO_KERNEL_RUN (1ull << 53)
#define PTE_NO_USER_RUN (1ull << 54)
#define PTE_LENT (1ull << 55)        /* the processor leaves it to us */
#define TABLE_NO_KERNEL_RUN (1ull << 59)
#define TABLE_NO_USER (1ull << 61)

static inline u64 page_entry(u64 physical, u64 rights) {
    u64 e = physical | PTE_PAGE | PTE_USED;
    int runs = !(rights & (MAP_NO_RUN | MAP_DEVICE));
    if (!(rights & MAP_DEVICE)) e |= PTE_MEMORY | PTE_SHARED;
    if (!(rights & MAP_WRITE)) e |= PTE_READ_ONLY;
    if (rights & MAP_USER) e |= PTE_FOR_USER | PTE_ONE_SPACE;
    if (rights & LENT) e |= PTE_LENT;
    /* the kernel never runs a program's page, nor a program the kernel's */
    if (!runs || rights & MAP_USER) e |= PTE_NO_KERNEL_RUN;
    if (!runs || !(rights & MAP_USER)) e |= PTE_NO_USER_RUN;
    return e;
}
static inline u64 large_entry(u64 physical, u64 rights) {
    return (page_entry(physical, rights) & ~PTE_PAGE) | PTE_BLOCK;
}
static inline u64 table_entry(u64 physical, u64 user) {
    return physical | PTE_PAGE | (user ? TABLE_NO_KERNEL_RUN : TABLE_NO_USER);
}
static inline u64 entry_rights(u64 e) {
    if (!(e & 1)) return 0;
    u64 user = e & PTE_FOR_USER;
    return PRESENT | (e & PTE_READ_ONLY ? 0 : MAP_WRITE) |
           (user ? MAP_USER : 0) | (e & PTE_MEMORY ? 0 : MAP_DEVICE) |
           (e & (user ? PTE_NO_USER_RUN : PTE_NO_KERNEL_RUN) ? MAP_NO_RUN : 0) |
           (e & PTE_LENT ? LENT : 0);
}
static inline int entry_is_large(u64 entry) {
    return (entry & 3) == PTE_BLOCK;
}
/* The part of the processor that reads the tables must see the new entry before
 * the next instruction uses it. */
static inline void tables_changed(void) {
    __asm__ volatile("dsb ishst; isb" ::: "memory");
}
