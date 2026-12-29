/* image.c — see image.h */
#include "image.h"
#include "../arch/cpu.h"
#include "elf.h"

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
    if (e->class != 2 || e->order != 1 || e->machine != ELF_MACHINE || e->type != 2)
        return "this is not a linked program for " MACHINE_NAME;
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

const void *image_at(const struct image *image, u64 address, u64 bytes) {
    for (int i = 0; i < part_count(image); i++) {
        const struct part *p = part_of(image, i);
        u64 offset = address - p->virtual;
        if (p->type == PART_LOAD && address >= p->virtual &&
            offset <= p->in_file && bytes <= p->in_file - offset)
            return image->file + p->offset + offset;
    }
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
                *entry = table_entry(next, 0);
            }
            /* somebody mapped a large page here before */
            if (entry_is_large(*entry)) return 0;
            table = at(r, *entry & ENTRY_ADDRESS);
        }
        table[v >> last & (TABLE_ENTRIES - 1)] =
            last == LARGE_SHIFT ? large_entry(p, rights) : page_entry(p, rights);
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

/* Maps memory from start to end at offset + its address, without parts
 * that are kept back. */
static int map_memory(struct region *r, u64 root, u64 offset, u64 start,
                      u64 end, u64 rights, const struct boot_info *boot) {
    for (u32 i = 0; i < boot->used_count; i++) {
        const struct used_range *u = &boot->used[i];
        u64 from = u->start, to = from + u->pages * PAGE;
        if (u->use != USE_KEPT_BACK || from >= end || to <= start) continue;
        return (start >= from ||
                map_memory(r, root, offset, start, from, rights, boot)) &&
               (end <= to ||
                map_memory(r, root, offset, to, end, rights, boot));
    }
    return map(r, root, offset + start, start, end - start, rights);
}

/* The two sets of page tables that bootinfo.h describes. 0: no room. */
static int build_tables(struct region *r, struct boot_info *boot,
                        const struct image *image, u64 copied_to, u64 stack) {
    const u64 low_end = 1ull << 32;
    u64 own = take_pages(r, 1), firmware = take_pages(r, 1);
    if (!own || !firmware || !map_image(r, own, image, copied_to) ||
        !map(r, own, STACK_TOP - STACK_PAGES * PAGE, stack, STACK_PAGES * PAGE,
             MAP_WRITE | MAP_NO_RUN) ||
        (ONE_ROOT && !map(r, firmware, 0, 0, low_end, MAP_WRITE)))
        return 0;
    const void *ranges = at(r, boot->map);
    u64 count = boot->map_bytes / boot->map_stride;
    for (u64 i = 0; i < count;) {
        const struct firmware_range *f =
            range_at(ranges, boot->map_stride, i++);
        /* Registers that the firmware's functions use, such as those of its flash
         * memory. On x86-64 the first 4 GiB are mapped anyway. */
        if (f->type == RANGE_REGISTERS && f->attributes & RANGE_FOR_RUNTIME &&
            !ONE_ROOT &&
            !map(r, firmware, f->start, f->start, f->pages * PAGE,
                 MAP_WRITE | MAP_NO_RUN | MAP_DEVICE))
            return 0;
        if (!is_memory(f->type)) continue;
        /* neighbours together, so that large pages fit more often */
        u64 start = f->start, end = start + f->pages * PAGE;
        for (; i < count; i++, end += f->pages * PAGE) {
            f = range_at(ranges, boot->map_stride, i);
            if (!is_memory(f->type) || f->start != end) break;
        }
        if (!map_memory(r, own, DIRECT, start, end, MAP_WRITE | MAP_NO_RUN,
                        boot))
            return 0;
        if (ONE_ROOT && start < low_end) start = low_end;
        if (end > start && !map(r, firmware, start, start, end - start,
                                MAP_WRITE))
            return 0;
    }
    for (u32 i = 0; i < COUNT(boot->registers); i++) {
        const struct used_range *g = &boot->registers[i];
        if (g->pages && !map(r, own, DIRECT + g->start, g->start,
                             g->pages * PAGE,
                             MAP_WRITE | MAP_NO_RUN | MAP_DEVICE))
            return 0;
    }
    /* With one root, the kernel's half has to be the same in both. */
    enum { HALF = TABLE_ENTRIES / 2 };
    if (ONE_ROOT)
        memcpy((u64 *)at(r, firmware) + HALF, (u64 *)at(r, own) + HALF,
               HALF * sizeof(u64));
    boot->tables = own;
    boot->firmware_tables = firmware;
    return 1;
}

static int use(struct boot_info *boot, enum use what, u64 start, u64 end) {
    if (boot->used_count >= COUNT(boot->used)) return 0;
    boot->used[boot->used_count++] = (struct used_range){
        .start = start, .pages = (end - start) / PAGE, .use = what
    };
    return 1;
}

/* A copy in pages of its own, with at least spare bytes of 0 behind it */
static u64 copy(struct region *r, u64 from, u64 bytes, u64 spare) {
    u64 to = take_pages(r, ROUND_UP(bytes + spare, PAGE) / PAGE);
    if (to) memcpy(at(r, to), at(r, from), bytes);
    return to;
}

u64 place_kernel(struct region *r, const struct image *image,
                 const struct boot_info *draft) {
    u64 begin = r->next, copied_to = image_copy(image, r), stack = r->next;
    if (!copied_to || !take_pages(r, STACK_PAGES)) return 0;
    u64 record = copy(r, 0, 0, sizeof *draft);
    if (!record) return 0;
    struct boot_info *boot = at(r, record);
    *boot = *draft;
    boot->magic = BOOT_MAGIC;
    boot->version = BOOT_VERSION;
    boot->size = sizeof *boot;
    /* one byte of 0 ends the text of the settings */
    boot->map = copy(r, draft->map, draft->map_bytes, MAP_SPARE);
    boot->settings = copy(r, draft->settings, draft->settings_bytes, 1);
    if (!boot->map || !boot->settings) return 0;
    if (draft->board_bytes &&
        !(boot->board = copy(r, draft->board, draft->board_bytes, 0)))
        return 0;
    u64 record_end = r->next;
    if (draft->bundle_bytes) {
        boot->bundle = copy(r, draft->bundle, draft->bundle_bytes, 0);
        if (!boot->bundle) return 0;
    }
    if (draft->next_kernel_bytes) {
        boot->next_kernel =
            copy(r, draft->next_kernel, draft->next_kernel_bytes, 0);
        if (!boot->next_kernel) return 0;
    }
    u64 tables = r->next;
    if (!build_tables(r, boot, image, copied_to, stack) ||
        !use(boot, USE_IMAGE, begin, stack) ||
        !use(boot, USE_STACK, stack, record) ||
        !use(boot, USE_RECORD, record, record_end) ||
        (record_end != tables && !use(boot, USE_BUNDLE, record_end, tables)) ||
        !use(boot, USE_TABLES, tables, r->next))
        return 0;
    return record;
}
