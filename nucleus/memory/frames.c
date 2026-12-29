/* frames.c — see frames.h */
#include "frames.h"
#include "../../lib/kernel/events.h"

struct frames the_frames;

int frame_is_taken(const struct frames *f, u64 physical) {
    u64 n = physical / PAGE;
    return n >= f->count || f->taken[n / 64] >> n % 64 & 1;
}

static void mark(struct frames *f, u64 start, u64 pages, int taken) {
    u64 first = start / PAGE;
    for (u64 n = first; n < first + pages && n < f->count; n++)
        if (taken)
            f->taken[n / 64] |= 1ull << n % 64;
        else
            f->taken[n / 64] &= ~(1ull << n % 64);
}

/* The first address from start on where so many pages touch no used range */
static u64 beside_used(const struct boot_info *boot, u64 start, u64 pages) {
    for (u32 i = 0; i < boot->used_count; i++) {
        const struct used_range *u = &boot->used[i];
        if (start < u->start + u->pages * PAGE &&
            u->start < start + pages * PAGE) {
            start = u->start + u->pages * PAGE;
            i = (u32)-1; /* and again from the first range */
        }
    }
    return start;
}

const char *frames_start(struct frames *f, const struct boot_info *boot,
                         u64 seen_at) {
    const void *map = (const void *)(seen_at + boot->map);
    if (boot->map_stride < sizeof(struct firmware_range) ||
        boot->used_count > COUNT(boot->used))
        return "the boot record's memory map is damaged";
    u64 ranges = boot->map_bytes / boot->map_stride, end = 0;
    for (u64 i = 0; i < ranges; i++) {
        const struct firmware_range *r = range_at(map, boot->map_stride, i);
        if (is_free_after_boot(r->type) && r->start + r->pages * PAGE > end)
            end = r->start + r->pages * PAGE;
    }
    *f = (struct frames){ .count = end / PAGE, .seen_at = seen_at };
    if (!end) return "the memory map has no free memory";

    /* the bits themselves need memory: the first free range that has room */
    u64 words = ROUND_UP(f->count, 64) / 64;
    u64 pages = ROUND_UP(words * 8, PAGE) / PAGE, place = 0;
    for (u64 i = 0; i < ranges && !place; i++) {
        const struct firmware_range *r = range_at(map, boot->map_stride, i);
        if (!is_free_after_boot(r->type)) continue;
        /* address 0 stands for "no frame" */
        u64 p = beside_used(boot, r->start ? r->start : PAGE, pages);
        if (p + pages * PAGE <= r->start + r->pages * PAGE) place = p;
    }
    if (!place) return "no free range has room for the list of frames";
    f->taken = (u64 *)(seen_at + place);
    memset(f->taken, 0xff, words * 8);

    for (u64 i = 0; i < ranges; i++) {
        const struct firmware_range *r = range_at(map, boot->map_stride, i);
        if (is_free_after_boot(r->type)) mark(f, r->start, r->pages, 0);
    }
    /* if two entries contradict each other, the careful one counts */
    for (u64 i = 0; i < ranges; i++) {
        const struct firmware_range *r = range_at(map, boot->map_stride, i);
        if (!is_free_after_boot(r->type)) mark(f, r->start, r->pages, 1);
    }
    for (u32 i = 0; i < boot->used_count; i++)
        mark(f, boot->used[i].start, boot->used[i].pages, 1);
    mark(f, place, pages, 1);
    mark(f, 0, 1, 1);
    for (u64 n = 0; n < f->count; n++) f->free += !frame_is_taken(f, n * PAGE);
    return 0;
}

/* ---- taking and giving ---- */
u64 frame_take(struct frames *f) {
    u64 words = ROUND_UP(f->count, 64) / 64;
    for (u64 i = 0; i < words; i++) {
        u64 word = (f->next_word + i) % words;
        if (!~f->taken[word]) continue;
        u64 n = word * 64 + (u64)__builtin_ctzll(~f->taken[word]);
        f->taken[word] |= 1ull << n % 64;
        f->next_word = word;
        f->free--;
        event(EVENT_TAKE, n * PAGE, f->free);
        return n * PAGE;
    }
    return 0;
}

u64 frames_take(struct frames *f, u64 n) {
    for (u64 first = n; first + n <= f->count; first += n) {
        u64 i = 0;
        while (i < n && !frame_is_taken(f, (first + i) * PAGE)) i++;
        if (i < n) continue;
        for (i = first; i < first + n; i++) {
            f->taken[i / 64] |= 1ull << i % 64;
            f->free--;
            event(EVENT_TAKE, i * PAGE, f->free);
        }
        return first * PAGE;
    }
    return 0;
}

int frame_give(struct frames *f, u64 physical) {
    u64 n = physical / PAGE;
    if (!n || n >= f->count || !frame_is_taken(f, physical)) return 0;
    f->taken[n / 64] &= ~(1ull << n % 64);
    f->free++;
    event(EVENT_GIVE, physical, f->free);
    return 1;
}
