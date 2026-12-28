/* bundle.c — see bundle.h */
#include "bundle.h"
#include "../../arch/cpu.h"
#include "../../boot/elf.h"

const struct bundle_entry *bundle_at(const void *file, u64 bytes, u64 i) {
    const struct bundle *b = file;
    if (bytes < sizeof *b || memcmp(b->magic, "GLIMPROG", 8) ||
        b->count > (bytes - sizeof *b) / sizeof *b->entries || i >= b->count)
        return 0;
    const struct bundle_entry *e = &b->entries[i];
    /* the ELF header is read as a structure, so it must lie on a border of 8 */
    if (e->name[sizeof e->name - 1] || e->offset % 8 || e->offset > bytes ||
        e->bytes > bytes - e->offset)
        return 0;
    return e;
}

static const struct part *load_part(const void *file, int i) {
    const struct elf *e = file;
    const struct part *p = (const void *)((const u8 *)file + e->parts);
    for (int k = 0; k < e->part_count; k++)
        if (p[k].type == PART_LOAD && p[k].in_memory && !i--) return &p[k];
    return 0;
}

int program_part(const void *file, int i, struct program_part *part) {
    const struct part *p = load_part(file, i);
    if (!p) return 0;
    *part = (struct program_part){
        .address = p->virtual,
        .in_memory = p->in_memory,
        .in_file = p->in_file,
        .from = (const u8 *)file + p->offset,
        .may_write = (p->flags & PART_WRITE) != 0,
        .may_run = (p->flags & PART_RUN) != 0,
    };
    return 1;
}

const char *program_check(const void *file, u64 bytes, u64 end, u64 *entry) {
    const struct elf *e = file;
    if (bytes < sizeof *e || memcmp(e->magic, "\177ELF", 4))
        return "this is not an ELF file";
    if (e->class != 2 || e->order != 1 || e->machine != ELF_MACHINE || e->type != 2)
        return "this is not a linked program for " MACHINE_NAME;
    if (e->part_size != sizeof(struct part) || e->parts % 8 ||
        e->parts > bytes ||
        e->part_count * sizeof(struct part) > bytes - e->parts)
        return "the list of its parts is damaged";
    const struct part *p;
    u64 last = PAGE; /* the page at 0 stays empty, for null pointers */
    int runs = 0;
    for (int i = 0; (p = load_part(file, i)); i++) {
        if (p->offset > bytes || p->in_file > bytes - p->offset)
            return "the end of the file is missing";
        if (p->in_file > p->in_memory || p->virtual % PAGE ||
            p->virtual >= end || p->in_memory > end - p->virtual)
            return "a part has an address that no program can have";
        if (p->virtual < last) return "its parts overlap or are in disorder";
        if (p->flags & PART_WRITE && p->flags & PART_RUN)
            return "a part could be written and run";
        last = p->virtual + ROUND_UP(p->in_memory, PAGE);
        runs |= p->flags & PART_RUN && e->entry >= p->virtual &&
                e->entry - p->virtual < p->in_file;
    }
    if (!runs) return "it does not begin in a part that can run";
    *entry = e->entry;
    return 0;
}
