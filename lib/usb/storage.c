/* storage.c — see storage.h. The section numbers are from "USB Mass Storage
 * Class, Bulk-Only Transport", revision 1.0. The commands inside of it are
 * those of SCSI. Their fields are described in Seagate's "SCSI Commands
 * Reference Manual", 100293068, revision J. */
#include "storage.h"

enum { PIECE = 64 << 10, MOST = STORAGE_MOST * PAGE, PATIENCE = 3000 };
static struct {
    struct device *device; /* 0: there is none, or it is gone */
    u8 configuration, interface;
    struct pipe {
        u8 address;
        u32 packet, burst;
        struct ring ring;
    } in, out;
    u8 *buffer, *envelope;
    u32 tag;
    /* the card; blocks is 0 if there is none that we know */
    u32 sector;
    u64 blocks;
    /* why it has refused the last command (section 3.37 of the manual) */
    u8 key, reason, detail;
} reader;

/* the numbers in a command have their highest byte first, the others not */
static void put_high(u8 *b, u32 v, int bytes) {
    while (bytes--) b[bytes] = (u8)v, v >>= 8;
}
static u32 get_high(const u8 *b) {
    return (u32)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
}

/* ---- one transfer ---- */
void storage_forget(void) {
    reader.device = 0;
    reader.blocks = 0;
}

/* How many bytes were moved, or -1: the device has stopped this transfer, and
 * will say why. If the device is gone, reader.device is 0 afterwards. */
static int move(struct pipe *p, void *memory, u32 bytes) {
    struct device *d = reader.device;
    if (!d) return -1;
    u32 place = ring_order(&p->ring, physical(memory), bytes,
                           ORDER_NORMAL << 10 | REPORT | REPORT_SHORT);
    usb_ring_bell(d->slot, endpoint_number(p->address));
    u32 code = ring_wait(&p->ring, place, PATIENCE);
    if (code == DONE || code == DONE_SHORT)
        return (int)(bytes - p->ring.rest[place]);
    if (code != STALLED || !device_clear(d, p->address, &p->ring)) storage_forget();
    return -1;
}

/* ---- one command (section 5): 31 bytes with the command, then its data, then
 * 13 bytes that say how it went ---- */
static u32 command(const u8 *c, u32 length, int in, u32 bytes) {
    enum { REQUEST = 31, ANSWER = 13 };
    u8 *e = reader.envelope;
    u32 moved = 0;
    reader.key = reader.reason = reader.detail = 0;
    memset(e, 0, REQUEST);
    memcpy(e, "USBC", 4);
    *(u32 *)(e + 4) = ++reader.tag;
    *(u32 *)(e + 8) = bytes;
    e[12] = in ? 0x80 : 0;
    e[14] = (u8)length;
    memcpy(e + 15, c, length);
    if (move(&reader.out, e, REQUEST) != REQUEST) return 0;
    while (moved < bytes) {
        u32 want = MIN(bytes - moved, PIECE);
        int got = move(in ? &reader.in : &reader.out, reader.buffer + moved,
                       want);
        if (got > 0) moved += (u32)got;
        if (got != (int)want) break;
    }
    /* Figure 2: if it has stopped here as well, ask once more. */
    int got = move(&reader.in, e, ANSWER);
    if (got < 0) got = move(&reader.in, e, ANSWER);
    if (got != ANSWER || memcmp(e, "USBS", 4) ||
        *(u32 *)(e + 4) != reader.tag || e[12] > 1) {
        storage_forget(); /* we do not understand each other any more */
        return 0;
    }
    /* bytes that are missing may have been filled with anything */
    return !e[12] && moved == bytes && !*(u32 *)(e + 8);
}

enum {
    IS_READY = 0x00,
    WHY = 0x03,
    WHAT = 0x12,
    SIZE = 0x25,
    READ = 0x28,
    WRITE = 0x2a,
    FLUSH = 0x35
};

/* 1 if the disk has done it. If it has refused, reader.key and the two after it
 * say why. */
static int order(const u8 *c, u32 length, int in, u32 bytes) {
    if (command(c, length, in, bytes)) return 1;
    if (!reader.device) return 0;
    const u8 why[6] = { WHY, 0, 0, 0, 18, 0 };
    u8 *answer = reader.buffer;
    if (command(why, sizeof why, 1, 18)) {
        reader.key = answer[2] & 15;
        reader.reason = answer[12];
        reader.detail = answer[13];
    }
    return 0;
}

/* ---- the reader ---- */
static int is_reader(struct device *d) {
    enum { INTERFACE = 4, ENDPOINT = 5, COMPANION = 0x30 };
    enum { STORAGE = 8, SCSI = 6, BULK_ONLY = 0x50, BULK = 2 };
    int ours = 0;
    struct pipe *last = 0;
    reader.in.address = reader.out.address = 0;
    if (device_ask(d, 0x80, GET_DESCRIPTOR, CONFIGURATION << 8, 0, 9) != 9)
        return 0;
    u16 bytes = (u16)MIN(d->data[2] | d->data[3] << 8, PAGE);
    int got = device_ask(d, 0x80, GET_DESCRIPTOR, CONFIGURATION << 8, 0, bytes);
    if (got < 9) return 0;
    reader.configuration = d->data[5];
    /* a list, in which every entry begins with its length and its kind */
    const u8 *end = d->data + got;
    for (const u8 *e = d->data; e + 2 <= end && *e >= 2 && e + *e <= end;
         e += *e) {
        if (e[1] == INTERFACE) {
            if (reader.in.address && reader.out.address) break;
            ours = !e[3] && e[5] == STORAGE && e[6] == SCSI &&
                   e[7] == BULK_ONLY;
            if (ours) reader.interface = e[2];
        }
        if (e[1] == ENDPOINT) last = 0;
        if (e[1] == ENDPOINT && ours && (e[3] & 3) == BULK) {
            last = e[2] >> 7 ? &reader.in : &reader.out;
            last->address = e[2];
            last->packet = (e[4] | e[5] << 8) & 0x7ff;
            last->burst = 0;
        }
        if (e[1] == COMPANION && last) last->burst = e[2];
    }
    return reader.in.address && reader.out.address;
}

static int open_pipe(struct pipe *p) {
    return device_open(reader.device, p->address, p->packet, p->burst,
                       &p->ring);
}

const char *storage_start(void) {
    storage_forget();
    struct device *d = device_find(is_reader);
    if (!d) return "there is no card reader";
    reader.device = d;
    /* The memory for one order must not cross a multiple of 64 KiB (xHCI 1.2c,
     * section 6.4.1). So the buffer begins at one. */
    u8 *room = usb_pages((MOST + PIECE) / PAGE);
    reader.envelope = usb_pages(1);
    if (room && reader.envelope &&
        device_ask(d, 0x00, SET_CONFIGURATION, reader.configuration, 0, 0) >=
            0 &&
        open_pipe(&reader.in) && open_pipe(&reader.out)) {
        reader.buffer = room + (ROUND_UP(physical(room), PIECE) -
                                physical(room));
        return 0;
    }
    storage_forget();
    return "the card reader does not start";
}

/* ---- the card ---- */
static u32 cards;
u64 storage_blocks(void) { return reader.blocks; }
u32 storage_number(void) { return cards; }
u32 storage_sector(void) { return reader.sector; }

const char *storage_card(void) {
    enum { NEWS = 6, NOT_YET = 0x04, NO_CARD = 0x3a };
    const u8 ready[6] = { IS_READY }, size[10] = { SIZE };
    const u8 what[6] = { WHAT, 0, 0, 0, 36, 0 };
    const u8 *answer = reader.buffer;
    int another = !reader.blocks;
    reader.blocks = 0;
    if (!reader.device) return "there is no card reader";
    /* It tells the news once, for example that this is another card. */
    for (int i = 0; !order(ready, sizeof ready, 0, 0); i++) {
        if (!reader.device) return "the card reader does not answer";
        if (reader.reason == NO_CARD) return "there is no card in the reader";
        if (i == 5 || (reader.key != NEWS && reader.reason != NOT_YET))
            return "the card does not get ready";
        another = 1;
        if (reader.reason == NOT_YET) usb_wait(100);
    }
    if (!order(what, sizeof what, 1, 36) || answer[0] & 31)
        return "this is not a disk";
    if (!order(size, sizeof size, 1, 8)) return "the card has no size";
    u64 sectors = get_high(answer) + 1ull;
    reader.sector = get_high(answer + 4);
    if (reader.sector < 512 || PAGE % reader.sector || sectors > ~0u)
        return "the card has a size that we do not support";
    reader.blocks = sectors / (PAGE / reader.sector);
    cards += (u32)another;
    return 0;
}

static int sectors(u8 what, u64 block, u32 n) {
    u32 each = PAGE / reader.sector;
    u8 c[10] = { what };
    if (!n || n > STORAGE_MOST || block + n > reader.blocks) return 0;
    put_high(c + 2, (u32)block * each, 4);
    put_high(c + 7, n * each, 2);
    if (order(c, sizeof c, what == READ, n * PAGE)) return 1;
    reader.blocks = 0;
    return 0;
}

int storage_read(u64 block, u32 n, void *to) {
    if (!sectors(READ, block, n)) return 0;
    memcpy(to, reader.buffer, n * PAGE);
    return 1;
}

int storage_write(u64 block, u32 n, const void *from) {
    if (n > STORAGE_MOST || !reader.blocks) return 0;
    memcpy(reader.buffer, from, n * PAGE);
    return sectors(WRITE, block, n);
}

int storage_flush(void) {
    const u8 flush[10] = { FLUSH };
    if (!reader.blocks) return 0;
    if (order(flush, sizeof flush, 0, 0)) return 1;
    reader.blocks = 0;
    return 0;
}
