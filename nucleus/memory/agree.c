/* agree.c — frames_agree() of frames.h, for tables that a loader has built. The
 * AArch64 nucleus that starts without one has its own (../aarch64/walk.c), which
 * also checks the rights of each page. */
#include "frames.h"
#include "../../arch/paging.h"

static int must_be_taken(const struct frames *f, u64 physical, const char *what,
                         struct text *why) {
    if (frame_is_taken(f, physical)) return 1;
    put(why, "the page at %llx is in use as %s, but the boot record calls it "
             "free", physical, what);
    return 0;
}

/* One table and all tables below it. v is the first virtual address that this
 * table translates, shift tells which of the four steps it belongs to. */
static int table_agrees(const struct frames *f, u64 table, u64 v, int shift,
                        struct text *why) {
    if (!must_be_taken(f, table, "a page table", why)) return 0;
    const u64 *entries = (const u64 *)(f->seen_at + table);
    for (u64 i = 0; i < TABLE_ENTRIES; i++) {
        u64 entry = entries[i], here = v + (i << shift);
        if (!entry_rights(entry)) continue;
        /* the upper half of the first table: bits 48 to 63 repeat bit 47 */
        if (shift == FIRST_SHIFT && i >= TABLE_ENTRIES / 2)
            here |= 0xffffull << 48;
        if (shift > LAST_SHIFT && !entry_is_large(entry)) {
            if (!table_agrees(f, entry & ENTRY_ADDRESS, here,
                              shift - SHIFT_STEP, why))
                return 0;
        } else if (here >= IMAGE_BASE &&
                   !must_be_taken(f, entry & ENTRY_ADDRESS,
                                  here < STACK_TOP - STACK_PAGES * PAGE
                                      ? "a part of the kernel"
                                      : "the kernel's stack", why))
            /* below IMAGE_BASE lies the direct map, which shows free memory */
            return 0;
    }
    return 1;
}

int frames_agree(const struct frames *f, const struct boot_info *boot,
                 struct text *why) {
    return table_agrees(f, boot->tables, 0, FIRST_SHIFT, why) &&
           must_be_taken(f, boot->firmware_tables, "a page table", why) &&
           must_be_taken(f, (u64)boot - f->seen_at, "the boot record", why) &&
           must_be_taken(f, boot->map, "the memory map", why);
}
