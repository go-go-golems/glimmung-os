/* symbols.c — see symbols.h. The file comes from outside, so every number in it
 * is checked before it is used. */
#include "symbols.h"
#include "elf.h"

struct names {
    const struct symbol *list;
    u64 count;
    const char *text;
    u64 text_bytes; /* the last one is 0 */
    const struct section *sections;
    u16 section_count;
};

static int inside(const struct image *image, u64 offset, u64 bytes) {
    return offset <= image->bytes && bytes <= image->bytes - offset;
}

static int find_names(const struct image *image, struct names *n) {
    const struct elf *e = (const void *)image->file;
    if (e->section_size != sizeof(struct section) ||
        !inside(image, e->sections, e->section_count * sizeof(struct section)))
        return 0;
    const struct section *all = (const void *)(image->file + e->sections);
    for (int i = 0; i < e->section_count; i++) {
        const struct section *s = &all[i];
        if (s->type != SECTION_SYMBOLS || s->link >= e->section_count) continue;
        const struct section *t = &all[s->link];
        if (!inside(image, s->offset, s->bytes) || !t->bytes ||
            !inside(image, t->offset, t->bytes) ||
            image->file[t->offset + t->bytes - 1])
            return 0;
        *n = (struct names){ (const void *)(image->file + s->offset),
                             s->bytes / sizeof(struct symbol),
                             (const char *)image->file + t->offset, t->bytes,
                             all, e->section_count };
        return 1;
    }
    return 0;
}

u64 symbol_address(const struct image *image, const char *name) {
    struct names n;
    if (!find_names(image, &n)) return 0;
    for (u64 i = 0; i < n.count; i++)
        if (n.list[i].name < n.text_bytes &&
            same_text(n.text + n.list[i].name, name))
            return n.list[i].value;
    return 0;
}

/* Can this symbol be the name of the address? A label in assembly code has no
 * size and no kind. It counts for the code behind it, and not for data: there
 * it would give its name to everything up to the next variable. Compilers for
 * AArch64 put $x and $d in between, for code and data. */
static int may_name(const struct names *n, const struct symbol *s,
                    u64 address) {
    int kind = s->info & 15;
    if (!s->section || s->section >= n->section_count || !s->name ||
        s->name >= n->text_bytes || s->value > address ||
        n->text[s->name] == '$')
        return 0;
    const struct section *in = &n->sections[s->section];
    if (address < in->address || address - in->address >= in->bytes) return 0;
    return kind == SYMBOL_FUNCTION || kind == SYMBOL_VARIABLE ||
           (kind == SYMBOL_NOTHING && in->flags & SECTION_RUN);
}

const char *symbol_at(const struct image *image, u64 address, u64 *offset) {
    struct names n;
    const struct symbol *best = 0;
    if (!find_names(image, &n)) return 0;
    for (u64 i = 0; i < n.count; i++) {
        const struct symbol *s = &n.list[i];
        if (may_name(&n, s, address) && (!best || s->value > best->value))
            best = s;
    }
    if (!best || (best->size && address - best->value >= best->size)) return 0;
    *offset = address - best->value;
    return n.text + best->name;
}
