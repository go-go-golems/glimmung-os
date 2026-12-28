/* image.c — see image.h */
#include "image.h"

/* ---- the kernel's file: ELF for 64 bits, linked to a fixed address ---- */
struct elf {
    u8 magic[4], class, order, version, padding[9];
    u16 type, machine;
    u32 file_version;
    u64 entry, parts, sections;
    u32 flags;
    u16 size, part_size, part_count, section_size, section_count, names;
};

struct part {
    u32 type, flags;
    u64 offset, virtual, physical, in_file, in_memory, alignment;
};
enum { PART_LOAD = 1, PART_RUN = 1, PART_WRITE = 2 };

static const struct part *part_of(const struct image *image, int i) {
    const struct elf *e = (const void *)image->file;
    return (const struct part *)(image->file + e->parts) + i;
}
static int part_count(const struct image *image) {
    return ((const struct elf *)image->file)->part_count;
}

const char *image_check(struct image *image, const void *file, size_t bytes) {
    const struct elf *e = file;
    *image = (struct image){ .file = file, .bytes = bytes };
    if (bytes < sizeof *e || memcmp(e->magic, "\177ELF", 4))
        return "this is not an ELF file";
    if (e->class != 2 || e->order != 1 || e->machine != 62 || e->type != 2)
        return "this is not a linked program for x86-64";
    if (e->part_size != sizeof(struct part) || e->parts > bytes ||
        e->part_count * sizeof(struct part) > bytes - e->parts)
        return "the list of its parts is damaged";
    u64 low = ~0ull, high = 0;
    for (int i = 0; i < e->part_count; i++) {
        const struct part *p = part_of(image, i);
        if (p->type != PART_LOAD) continue;
        /* the end of a file is missing when a copy was interrupted */
        if (p->offset > bytes || p->in_file > bytes - p->offset)
            return "the end of the file is missing";
        if (p->in_file > p->in_memory || p->virtual % PAGE ||
            p->virtual < IMAGE_BASE || p->virtual >= STACK_TOP ||
            p->in_memory > STACK_TOP - p->virtual)
            return "a part has an address we do not support";
        low = MIN(low, p->virtual);
        if (p->virtual + p->in_memory > high)
            high = p->virtual + p->in_memory;
    }
    if (low >= high) return "it has no parts to load";
    if (e->entry < low || e->entry >= high)
        return "it begins outside of its own parts";
    image->start = low;
    image->pages = ROUND_UP(high - low, PAGE) / PAGE;
    image->entry = e->entry;
    return 0;
}

u64 take_pages(struct region *r, u64 n) {
    if (n > (r->end - r->next) / PAGE) return 0;
    u64 page = r->next;
    r->next += n * PAGE;
    memset(at(r, page), 0, n * PAGE);
    return page;
}

u64 image_copy(const struct image *image, struct region *r) {
    u64 to = take_pages(r, image->pages);
    for (int i = 0; to && i < part_count(image); i++) {
        const struct part *p = part_of(image, i);
        if (p->type != PART_LOAD) continue;
        memcpy(at(r, to + (p->virtual - image->start)), image->file + p->offset,
               p->in_file);
    }
    return to;
}

/* ---- page tables ---- */
/* Not every processor knows pages of 1 GiB, so 2 MiB is the largest we use. */
int map(struct region *r, u64 root, u64 v, u64 p, u64 bytes, u64 rights) {
    while (bytes) {
        int last = (v | p) % LARGE_PAGE == 0 && bytes >= LARGE_PAGE
                       ? LARGE_SHIFT
                       : LAST_SHIFT;
        u64 *table = at(r, root);
        for (int shift = FIRST_SHIFT; shift > last; shift -= SHIFT_STEP) {
            u64 *entry = &table[v >> shift & (TABLE_ENTRIES - 1)];
            if (!*entry) {
                u64 next = take_pages(r, 1);
                if (!next) return 0;
                /* all rights: the last entry decides */
                *entry = next | MAP_WRITE | PRESENT;
            }
            /* somebody mapped a large page here before */
            if (*entry & LARGE) return 0;
            table = at(r, *entry & ENTRY_ADDRESS);
        }
        table[v >> last & (TABLE_ENTRIES - 1)] =
            p | rights | PRESENT | (last == LARGE_SHIFT ? LARGE : 0);
        u64 step = 1ull << last;
        v += step, p += step, bytes -= step;
    }
    return 1;
}

int map_image(struct region *r, u64 root, const struct image *image,
              u64 copied_to) {
    for (int i = 0; i < part_count(image); i++) {
        const struct part *p = part_of(image, i);
        if (p->type != PART_LOAD) continue;
        u64 rights = (p->flags & PART_WRITE ? MAP_WRITE : 0) |
                     (p->flags & PART_RUN ? 0 : MAP_NO_RUN);
        if (!map(r, root, p->virtual, copied_to + (p->virtual - image->start),
                 ROUND_UP(p->in_memory, PAGE), rights))
            return 0;
    }
    return 1;
}

int build_tables(struct boot_info *boot, struct region *r,
                 const struct image *image, u64 copied_to, u64 stack) {
    const u64 low_end = 1ull << 32;
    u64 own = take_pages(r, 1), firmware = take_pages(r, 1);
    if (!own || !firmware || !map_image(r, own, image, copied_to) ||
        !map(r, own, STACK_TOP - STACK_PAGES * PAGE, stack, STACK_PAGES * PAGE,
             MAP_WRITE | MAP_NO_RUN) ||
        !map(r, firmware, 0, 0, low_end, MAP_WRITE))
        return 0;
    const void *ranges = at(r, boot->map);
    u64 count = boot->map_bytes / boot->map_stride;
    for (u64 i = 0; i < count;) {
        const struct firmware_range *f =
            range_at(ranges, boot->map_stride, i++);
        if (!is_memory(f->type)) continue;
        /* neighbours together, so that large pages fit more often */
        u64 start = f->start, end = start + f->pages * PAGE;
        for (; i < count; i++, end += f->pages * PAGE) {
            f = range_at(ranges, boot->map_stride, i);
            if (!is_memory(f->type) || f->start != end) break;
        }
        if (!map(r, own, DIRECT + start, start, end - start,
                 MAP_WRITE | MAP_NO_RUN))
            return 0;
        if (start < low_end) start = low_end;
        if (end > start && !map(r, firmware, start, start, end - start,
                                MAP_WRITE))
            return 0;
    }
    /* the kernel's half is the same in both */
    enum { HALF = TABLE_ENTRIES / 2 };
    memcpy((u64 *)at(r, firmware) + HALF, (u64 *)at(r, own) + HALF,
           HALF * sizeof(u64));
    boot->tables = own;
    boot->firmware_tables = firmware;
    return 1;
}
