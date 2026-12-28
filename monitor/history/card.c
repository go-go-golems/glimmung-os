/* card.c — see card.h.
 *
 * A mistake in this file could destroy somebody's card. tools/make-card has
 * prepared ours: a table of its parts (GPT; UEFI 2.10, section 5.3), and a mark
 * at the beginning of our part, which repeats the part's own number and size.
 * We write only if all of it fits together, and we never write a mark. */
#include "card.h"
#include "../../lib/usb/storage.h"

/* the number that says what the part is for, from tools/make-card */
static const u8 our_kind[16] = { 0x18, 0xfd, 0xdb, 0x23, 0x41, 0xfb,
                                 0xe2, 0x48, 0xa1, 0xf4, 0x08, 0xe8,
                                 0xa1, 0x62, 0x1d, 0x7f };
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

static struct {
    u64 first, blocks; /* 0: we have none */
} part;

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

const char *card_find(void) {
    static struct header h;
    static u8 raw[PAGE];
    u32 sector = storage_sector();
    u64 sectors = storage_blocks() * (PAGE / sector);
    part.blocks = 0;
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
        if (ours) return "the card has two parts for the history";
        ours = &e[i];
    }
    if (!ours) return "the card has no part for the history";
    for (u32 i = 0; i < h.count; i++)
        if (&e[i] != ours && memcmp(e[i].kind, nothing, 16) &&
            e[i].first <= ours->last && ours->first <= e[i].last)
            return "another part of the card overlaps ours";
    u64 begin = ours->first * sector,
        bytes = (ours->last - ours->first + 1) * sector;
    if (begin % PAGE || bytes % PAGE) return "our part has a strange size";

    struct mark good = { .magic = "GLIMDEBUG 1\n", .bytes = bytes }, mark;
    memcpy(good.number, ours->number, 16);
    good.checksum = crc32(&good, offsetof(struct mark, checksum));
    if (!storage_read(begin / PAGE, 1, raw)) return "our part cannot be read";
    memcpy(&mark, raw, sizeof mark);
    if (memcmp(&mark, &good, offsetof(struct mark, checksum) + 4))
        return "the part for the history does not have our mark";
    part.first = begin / PAGE;
    part.blocks = bytes / PAGE;
    return 0;
}

u64 card_blocks(void) { return part.blocks; }

static int inside(u64 block, u32 n) {
    return n && block < part.blocks && n <= part.blocks - block;
}
int card_read(u64 block, u32 n, void *to) {
    return inside(block, n) && storage_read(part.first + block, n, to);
}
int card_write(u64 block, u32 n, const void *from) {
    return block && inside(block, n) &&
           storage_write(part.first + block, n, from);
}
int card_flush(void) { return part.blocks && storage_flush(); }
