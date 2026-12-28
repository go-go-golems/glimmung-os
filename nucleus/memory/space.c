/* space.c — see space.h */
#include "space.h"
#include "../../arch/paging.h"
#include "frames.h"

enum { HALF = TABLE_ENTRIES / 2 };
/* LENT in an entry: the frame belongs to somebody else. */
static u64 *kernel_tables;

static u64 *seen(u64 physical) { return (u64 *)(DIRECT + physical); }

void spaces_start(u64 kernel) { kernel_tables = seen(kernel); }

static u64 take(struct space *s) {
    u64 frame = s->pages < s->most ? frame_take(&the_frames) : 0;
    if (!frame) return 0;
    s->pages++;
    memset(seen(frame), 0, PAGE);
    return frame;
}

int space_start(struct space *s, u32 most) {
    *s = (struct space){ .most = most };
    s->tables = take(s);
    if (!s->tables) return 0;
    if (ONE_ROOT)
        memcpy(seen(s->tables) + HALF, kernel_tables + HALF,
               HALF * sizeof(u64));
    return 1;
}

/* The entry for this address in the last table, or 0. With add, missing tables
 * are made. */
static u64 *entry_of(struct space *s, u64 address, int add) {
    if (address >= SPACE_END) return 0;
    u64 *table = seen(s->tables);
    for (int shift = FIRST_SHIFT; shift > LAST_SHIFT; shift -= SHIFT_STEP) {
        u64 *entry = &table[address >> shift & (TABLE_ENTRIES - 1)];
        if (!*entry) {
            u64 next = add ? take(s) : 0;
            if (!next) return 0;
            *entry = table_entry(next, MAP_USER);
        }
        table = seen(*entry & ENTRY_ADDRESS);
    }
    return &table[address >> LAST_SHIFT & (TABLE_ENTRIES - 1)];
}

void *space_add(struct space *s, u64 address, u64 rights) {
    u64 *entry = address % PAGE ? 0 : entry_of(s, address, 1);
    u64 frame = entry && !*entry ? take(s) : 0;
    if (!frame) return 0;
    *entry = page_entry(frame, rights | MAP_USER);
    tables_changed();
    return seen(frame);
}

int space_lend(struct space *s, u64 address, u64 physical, u64 bytes,
               u64 rights) {
    for (u64 at = 0; at < bytes; at += PAGE) {
        u64 *entry = entry_of(s, address + at, 1);
        if (!entry || *entry) return 0;
        *entry = page_entry(physical + at,
                            rights | LENT | MAP_NO_RUN | MAP_USER);
    }
    tables_changed();
    return 1;
}

int space_keep(struct space *s, u64 address, u64 bytes) {
    for (u64 at = 0; at < bytes; at += PAGE) {
        u64 frame = frame_take(&the_frames);
        if (!frame) return 0;
        memset(seen(frame), 0, PAGE);
        if (!space_lend(s, address + at, frame, PAGE, MAP_WRITE)) return 0;
    }
    return 1;
}

int space_show_kernel(u64 place, u64 physical, u64 bytes) {
    for (u64 at = 0; at < bytes; at += PAGE) {
        u64 address = DIRECT + place + at, *table = kernel_tables;
        for (int shift = FIRST_SHIFT; shift > LAST_SHIFT; shift -= SHIFT_STEP) {
            u64 *entry = &table[address >> shift & (TABLE_ENTRIES - 1)];
            if (!*entry) {
                /* The first table is copied into each space, so a new entry
                 * there would be missing in those that exist. */
                u64 next = shift == FIRST_SHIFT ? 0 : frame_take(&the_frames);
                if (!next) return 0;
                memset(seen(next), 0, PAGE);
                *entry = table_entry(next, 0);
            }
            if (entry_is_large(*entry)) return 0;
            table = seen(*entry & ENTRY_ADDRESS);
        }
        table[address >> LAST_SHIFT & (TABLE_ENTRIES - 1)] =
            page_entry(physical + at, MAP_WRITE | MAP_NO_RUN | MAP_DEVICE);
    }
    tables_changed();
    return 1;
}

int space_lend_on(const struct space *from, u64 mine, struct space *to,
                  u64 address, u64 bytes) {
    for (u64 at = 0; at < bytes; at += PAGE) {
        const u64 *entry = entry_of((struct space *)from, mine + at, 0);
        u64 rights = entry ? entry_rights(*entry) : 0;
        if (!(rights & LENT) ||
            !space_lend(to, address + at, *entry & ENTRY_ADDRESS, PAGE,
                        rights & (MAP_WRITE | MAP_DEVICE)))
            return 0;
    }
    return 1;
}

u64 space_borrow(struct space *s) { return take(s); }
void space_return(struct space *s, u64 frame) {
    s->pages--;
    frame_give(&the_frames, frame);
}

static void give_back(u64 table, int shift, u32 entries) {
    for (u32 i = 0; i < entries; i++) {
        u64 entry = seen(table)[i];
        if (!entry_rights(entry)) continue;
        if (shift > LAST_SHIFT)
            give_back(entry & ENTRY_ADDRESS, shift - SHIFT_STEP, TABLE_ENTRIES);
        else if (!(entry_rights(entry) & LENT))
            frame_give(&the_frames, entry & ENTRY_ADDRESS);
    }
    frame_give(&the_frames, table);
}

void space_end(struct space *s) {
    if (s->tables) give_back(s->tables, FIRST_SHIFT, HALF);
    *s = (struct space){ 0 };
}

static int copy(const struct space *s, u64 address, u8 *memory, u64 bytes,
                u64 needs) {
    if (address >= SPACE_END || bytes > SPACE_END - address) return 0;
    while (bytes) {
        const u64 *entry = entry_of((struct space *)s, address, 0);
        if (!entry || (entry_rights(*entry) & needs) != needs) return 0;
        u64 n = MIN(bytes, PAGE - address % PAGE);
        u8 *there = (u8 *)seen(*entry & ENTRY_ADDRESS) + address % PAGE;
        if (needs & MAP_WRITE)
            memcpy(there, memory, n);
        else
            memcpy(memory, there, n);
        address += n, memory += n, bytes -= n;
    }
    return 1;
}
int space_read(const struct space *s, u64 from, void *to, u64 bytes) {
    return copy(s, from, to, bytes, PRESENT | MAP_USER);
}
int space_write(const struct space *s, u64 to, const void *from, u64 bytes) {
    return copy(s, to, (u8 *)from, bytes, PRESENT | MAP_USER | MAP_WRITE);
}
