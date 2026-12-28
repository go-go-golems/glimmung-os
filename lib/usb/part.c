/* part.c — see part.h.
 *
 * A mistake in this file could destroy somebody's card. tools/make-card has
 * prepared ours: a table of its parts (GPT; UEFI 2.10, section 5.3), and a mark
 * at the beginning of our part, which repeats the part's own number and size.
 * We write only if all of it fits together, and we never write a mark. */
#include "part.h"
#include "storage.h"

/* what each part is for: the number of its kind and the beginning of its mark,
 * both from tools/make-card */
static const struct {
    u8 kind[16];
    char mark[16];
} known[] = {
    [HISTORY_PART] = { { 0x18, 0xfd, 0xdb, 0x23, 0x41, 0xfb, 0xe2, 0x48,
                         0xa1, 0xf4, 0x08, 0xe8, 0xa1, 0x62, 0x1d, 0x7f },
                       "GLIMDEBUG 1\n" },
    [STORE_PART] = { { 0x1c, 0x4e, 0x4b, 0x1e, 0x0b, 0x08, 0xe9, 0x41,
                       0x84, 0x21, 0x5b, 0x98, 0x05, 0xb6, 0x4f, 0x33 },
                     "GLIMSTORE 1\n" },
};
struct header { /* table 5.5 */
    char magic[8];
    u32 version, bytes, checksum, unused;
    u64 here, other, first, last;
    u8 disk[16];
    u64 list;
    u32 count, each, list_checksum;
};
struct entry { /* table 5.6 */
    u8 kind[16], number[16];
    u64 first, last, attributes;
    u16 name[36];
};
struct mark {
    char magic[16];
    u8 number[16];
    u64 bytes;
    u32 checksum;
};

enum { MOST = 128 };
static u8 list[MOST * sizeof(struct entry) + 2 * PAGE];

/* Reads bytes from sector number n on. Where they are, or 0. */
static const void *read_sectors(u64 n, u64 bytes) {
    u64 at = n * storage_sector(), first = at / PAGE,
        blocks = ROUND_UP(at % PAGE + bytes, PAGE) / PAGE;
    if (blocks > sizeof list / PAGE || n > storage_blocks() * PAGE ||
        !storage_read(first, (u32)blocks, list))
        return 0;
    return list + at % PAGE;
}

const char *part_find(struct part *p, enum part_kind kind) {
    const u8 *our_kind = known[kind].kind;
    static struct header h;
    static u8 raw[PAGE];
    u32 sector = storage_sector();
    u64 sectors = storage_blocks() * (PAGE / sector);
    p->blocks = 0;
    const void *read = read_sectors(1, sector);
    if (!read) return "the card cannot be read";
    memcpy(raw, read, sector);
    memcpy(&h, raw, sizeof h);
    if (memcmp(h.magic, "EFI PART", 8)) return "the card has no GPT";
    memset(raw + offsetof(struct header, checksum), 0, 4);
    if (h.bytes < 92 || h.bytes > sector || crc32(raw, h.bytes) != h.checksum)
        return "the card's table is damaged";
    if (h.each != sizeof(struct entry) || !h.count || h.count > MOST)
        return "the card's table has a form that we do not know";
    const struct entry *e = read_sectors(h.list, h.count * h.each), *ours = 0;
    if (!e || crc32(e, h.count * h.each) != h.list_checksum)
        return "the card's list of parts is damaged";
    static const u8 nothing[16];
    for (u32 i = 0; i < h.count; i++) {
        if (!memcmp(e[i].kind, nothing, 16)) continue;
        if (e[i].first > e[i].last || e[i].last >= sectors)
            return "a part of the card lies outside of it";
        if (memcmp(e[i].kind, our_kind, 16)) continue;
        if (ours) return "the card has two parts of the same kind";
        ours = &e[i];
    }
    if (!ours) return "the card has no part for this";
    for (u32 i = 0; i < h.count; i++)
        if (&e[i] != ours && memcmp(e[i].kind, nothing, 16) &&
            e[i].first <= ours->last && ours->first <= e[i].last)
            return "another part of the card overlaps ours";
    u64 begin = ours->first * sector,
        bytes = (ours->last - ours->first + 1) * sector;
    if (begin % PAGE || bytes % PAGE) return "our part has a strange size";

    struct mark good = { .bytes = bytes }, mark;
    memcpy(good.magic, known[kind].mark, 16);
    memcpy(good.number, ours->number, 16);
    good.checksum = crc32(&good, offsetof(struct mark, checksum));
    if (!storage_read(begin / PAGE, 1, raw)) return "our part cannot be read";
    memcpy(&mark, raw, sizeof mark);
    if (memcmp(&mark, &good, offsetof(struct mark, checksum) + 4))
        return "our part does not have our mark";
    p->first = begin / PAGE;
    p->blocks = bytes / PAGE;
    return 0;
}

static int inside(const struct part *p, u64 block, u32 n) {
    return n && block < p->blocks && n <= p->blocks - block;
}
int part_read(const struct part *p, u64 block, u32 n, void *to) {
    return inside(p, block, n) && storage_read(p->first + block, n, to);
}
int part_write(const struct part *p, u64 block, u32 n, const void *from) {
    return block && inside(p, block, n) &&
           storage_write(p->first + block, n, from);
}
int part_flush(const struct part *p) { return p->blocks && storage_flush(); }
