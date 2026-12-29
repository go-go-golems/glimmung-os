/* look.c — see look.h */
#include "look.h"
#include "../arch/paging.h"

static const struct boot_info *boot;

void look_start(const struct boot_info *b) { boot = b; }

static int memory_at(u64 physical) {
    const void *map = (const void *)(DIRECT + boot->map);
    for (u64 i = 0; i < boot->map_bytes / boot->map_stride; i++) {
        const struct firmware_range *f = range_at(map, boot->map_stride, i);
        if (physical >= f->start && physical - f->start < f->pages * PAGE)
            return is_memory(f->type);
    }
    return 0;
}

u64 look_up(u64 tables, u64 address) {
    /* bits 48 to 63 have to repeat bit 47 */
    if ((u64)((i64)(address << 16) >> 16) != address) return 0;
    u64 table = tables & ENTRY_ADDRESS;
    for (int shift = FIRST_SHIFT;; shift -= SHIFT_STEP) {
        if (!memory_at(table)) return 0;
        const u64 *entries = (const u64 *)(DIRECT + table);
        u64 entry = entries[address >> shift & (TABLE_ENTRIES - 1)];
        if (!(entry & PRESENT)) return 0;
        int last = shift == LAST_SHIFT ||
                   (shift < FIRST_SHIFT && entry_is_large(entry));
        if (last) {
            u64 inside = (1ull << shift) - 1;
            u64 physical = (entry & ENTRY_ADDRESS & ~inside) |
                           (address & inside);
            return memory_at(physical) ? physical : 0;
        }
        table = entry & ENTRY_ADDRESS;
    }
}

u64 look(u64 tables, u64 address, void *to, u64 bytes) {
    u64 done = 0;
    while (done < bytes) {
        u64 from = look_up(tables, address + done);
        if (!from) break;
        /* the next page may be somewhere else */
        u64 n = MIN(bytes - done, PAGE - from % PAGE);
        memcpy((u8 *)to + done, (const void *)(DIRECT + from), n);
        done += n;
    }
    return done;
}

int poke(u64 tables, u64 address, u32 value) {
    u64 to = address % sizeof value ? 0 : look_up(tables, address);
    if (to) __atomic_store_n((u32 *)(DIRECT + to), value, __ATOMIC_RELEASE);
    return to != 0;
}
