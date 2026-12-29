/* smmu.c — which memory a device can reach, on AArch64: ../device/iommu.h for an
 * SMMUv3. The numbers of sections are those of Arm's "System Memory Management Unit
 * Architecture Specification", version 3.
 *
 * Each device has an entry of 64 bytes in a table, by its PCI number. The entry
 * says "refuse everything" or points to page tables. The unit gets orders through a
 * ring in memory, and writes what it has refused into another one. */
#include "../device/iommu.h"
#include "../../arch/aarch64/board.h"
#include "../../arch/cpu.h"
#include "../../arch/device.h"
#include "../memory/frames.h"

/* the registers (chapter 6). Those from 0x10000 on are in a page of their own */
enum {
    CAN = 0x00, SIZES = 0x04, WIDTHS = 0x14, CONTROL = 0x20, CONTROL_DONE = 0x24,
    MEMORY_KIND = 0x28, MORE_CONTROL = 0x2c, WHILE_OFF = 0x44, INTERRUPTS = 0x50,
    TABLE = 0x80, TABLE_SIZE = 0x88, ORDERS = 0x90, ORDERS_IN = 0x98,
    ORDERS_OUT = 0x9c, REPORTS = 0xa0, REPORTS_IN = 0x100a8,
    REPORTS_OUT = 0x100ac
};
const u64 iommu_bytes = 0x20000;
enum { ON = 1 << 0, REPORTS_ON = 1 << 2, ORDERS_ON = 1 << 3 }; /* CONTROL */
enum { DEVICES_KNOWN = 256 }; /* bus 0, as device.c looks for them */
enum { ORDER_BITS = 8, REPORT_BITS = 7 }; /* one page for each ring */

static volatile u8 *unit;
static u64 *streams; /* 8 words for each device */
static u64 *orders, *reports;
static u32 orders_in, reports_out, control, stuck, address_size;

static u64 *seen(u64 physical) { return (u64 *)(DIRECT + physical); }
static u64 table(void) {
    u64 frame = frame_take(&the_frames);
    if (frame) memset(seen(frame), 0, PAGE);
    return frame;
}
static u32 get(u32 at) { return device_read(unit + at); }
static void set(u32 at, u32 v) { device_write(unit + at, v); }
static void set64(u32 at, u64 v) { device_write64(unit + at, v); }
/* a word that the unit reads by itself, at any moment */
static void set_entry(u64 *entry, u64 v) {
    __atomic_store_n(entry, v, __ATOMIC_RELEASE);
}

static int becomes(u32 at, u32 bits, u32 value) {
    for (u32 i = 0; i < 10000000; i++, relax())
        if ((get(at) & bits) == value) return 1;
    return 0;
}
static int control_is(u32 v) {
    control = v;
    set(CONTROL, v);
    return becomes(CONTROL_DONE, ON | REPORTS_ON | ORDERS_ON, v);
}

/* ---- orders (chapter 4) ---- */
static void order(u64 low, u64 high) {
    u32 place = orders_in & ((1 << ORDER_BITS) - 1);
    orders[2 * place] = low;
    orders[2 * place + 1] = high;
    /* one bit more than the place needs says how often it went around */
    orders_in = (orders_in + 1) & ((2 << ORDER_BITS) - 1);
}
enum { FORGET_ENTRY = 0x03, FORGET_ENTRIES = 0x04, FORGET_DOMAIN = 0x28,
       FORGET_ALL_PAGES = 0x30, FINISH = 0x46 };
/* What was ordered is done, and accesses from before have come to their end. */
static int finish(void) {
    if (stuck) return 0;
    order(FINISH, 0);
    set(ORDERS_IN, orders_in);
    if (becomes(ORDERS_OUT, (2 << ORDER_BITS) - 1, orders_in)) return 1;
    stuck = 1;
    return 0;
}

const char *iommu_start(volatile u8 *registers) {
    /* section 6.3: tables of two kinds and their format, and that it looks into
     * the caches of the processors */
    enum { SECOND_STAGE = 1 << 0, FORMAT_64 = 1 << 3, SEES_CACHES = 1 << 4 };
    enum { PAGES_4K = 1 << 4 };
    unit = registers;
    u32 can = get(CAN), widths = get(WIDTHS);
    if (!(can & SECOND_STAGE) || !(can & FORMAT_64) || !(can & SEES_CACHES) ||
        !(widths & PAGES_4K) || (get(SIZES) & 63) < 8) {
        unit = 0;
        return "the unit is of a kind that we do not know";
    }
    address_size = MIN(widths & 7, 5);
    if (!control_is(0)) return "it does not go off";
    /* Until it is on, it refuses everything (6.3.15). */
    enum { REFUSE = 1 << 20 };
    if (!becomes(WHILE_OFF, 1u << 31, 0)) return "it is not ready";
    set(WHILE_OFF, REFUSE | 1u << 31);
    if (!becomes(WHILE_OFF, 1u << 31, 0)) return "it does not refuse";

    enum { TABLE_PAGES = DEVICES_KNOWN * 64 / PAGE };
    u64 s = frames_take(&the_frames, TABLE_PAGES), o = table(), r = table();
    if (!s || !o || !r) return "there is no memory for it";
    streams = seen(s);
    orders = seen(o);
    reports = seen(r);
    orders_in = reports_out = 0;
    /* section 5.2: bit 0 says that the entry counts, and with 0 in the three
     * bits behind it everything is refused */
    memset(streams, 0, TABLE_PAGES * PAGE);
    for (u32 i = 0; i < DEVICES_KNOWN; i++) streams[8 * i] = 1;

    set(INTERRUPTS, 0); /* we look at the reports by ourselves */
    set(MEMORY_KIND, 0xd75); /* rings and tables are in ordinary memory */
    set(MORE_CONTROL, 1 << 1); /* a device behind the table is reported */
    const u64 may_allocate = 1ull << 62;
    set64(TABLE, s | may_allocate);
    set(TABLE_SIZE, 8); /* one table with 2^8 entries */
    set64(ORDERS, o | may_allocate | ORDER_BITS);
    set(ORDERS_IN, 0);
    set(ORDERS_OUT, 0);
    set64(REPORTS, r | may_allocate | REPORT_BITS);
    set(REPORTS_IN, 0);
    set(REPORTS_OUT, 0);
    if (!control_is(ORDERS_ON)) return "it does not take orders";
    order(FORGET_ENTRIES, 31);
    order(FORGET_ALL_PAGES, 0);
    if (!finish()) return "it does not obey";
    return control_is(ORDERS_ON | REPORTS_ON) ? 0 : "it does not report";
}
const char *iommu_on(void) {
    return control_is(ORDERS_ON | REPORTS_ON | ON) ? 0 : "it does not go on";
}
int iommu_works(void) { return unit && control & ON && !stuck; }

/* ---- the tables of a device ----
 *
 * An SMMU can translate twice. We use only the second stage, whose tables have a
 * format of their own ("VMSAv8-64 stage 2" in the Arm manual). For addresses of 39
 * bits they have three levels. */
enum { S2_ENTRY = 3, S2_READ = 1 << 6, S2_WRITE = 1 << 7, S2_SHARED = 3 << 8,
       S2_USED = 1 << 10, S2_MEMORY = 15 << 2, S2_DEVICE = 1 << 2 };
/* Here lies the page of the ITS that a device writes to (its.c). It is where the
 * same thing is on x86-64. */
enum { DOORBELL_BYTES = 0x10000 };
#define DOORBELL 0xfee00000ull

static void entry_is(u16 device, u64 w0, u64 w2, u64 w3) {
    u64 *e = &streams[8 * device];
    /* The first word makes it valid, so it changes first to "refuse" and last to
     * its new value. */
    set_entry(&e[0], 1);
    order(FORGET_ENTRY | (u64)device << 32, 1);
    finish();
    set_entry(&e[1], 1ull << 44); /* the memory is as the device says */
    set_entry(&e[2], w2);
    set_entry(&e[3], w3);
    set_entry(&e[0], w0);
}

int iommu_let_pass(u16 device) {
    enum { PASS = 4 << 1 };
    if (device >= DEVICES_KNOWN) return 0;
    entry_is(device, PASS | 1, 0, 0);
    order(FORGET_ENTRY | (u64)device << 32, 1);
    return finish();
}

static int show(struct domain *d, u64 address, u64 frame, u64 kind) {
    u64 *t = seen(d->top);
    for (u32 shift = 30; shift > 12; shift -= 9) {
        u64 *entry = &t[address >> shift & 511];
        if (!*entry) {
            u64 next = table();
            if (!next) return 0;
            set_entry(entry, next | S2_ENTRY);
        }
        t = seen(*entry & 0x0000fffffffff000ull);
    }
    u64 *last = &t[address >> 12 & 511];
    if (*last) return 0;
    /* It asks again for what was missing, so there is nothing to forget. */
    set_entry(last, frame | kind | S2_USED | S2_ENTRY);
    return 1;
}

int domain_start(struct domain *d, u16 device, u16 number) {
    enum { SECOND_ONLY = 6 << 1 };
    *d = (struct domain){ .device = device, .number = number, .top = table() };
    if (device >= DEVICES_KNOWN || !d->top) return 0;
    if (board.its && !show(d, DOORBELL, board.its + DOORBELL_BYTES,
                           S2_WRITE | S2_DEVICE))
        return 0;
    /* section 5.2: the number of the domain; addresses of 64 - 25 bits; begin at
     * the first of three levels; tables in ordinary shared memory; the size of
     * physical addresses; format for 64 bits; report what is refused */
    u64 w2 = number | 25ull << 32 | 1ull << 38 | 1ull << 40 | 1ull << 42 |
             3ull << 44 | (u64)address_size << 48 | 1ull << 51 | 1ull << 58;
    entry_is(device, SECOND_ONLY | 1, w2, d->top);
    order(FORGET_ENTRY | (u64)device << 32, 1);
    order(FORGET_DOMAIN | (u64)number << 32, 0);
    return finish();
}

int domain_add(struct domain *d, u64 address, u64 frame) {
    return !(address >> DOMAIN_BITS) &&
           show(d, address, frame, S2_READ | S2_WRITE | S2_SHARED | S2_MEMORY);
}

static void tables_back(u64 t, u32 shift) {
    for (u32 i = 0; shift > 12 && i < 512; i++)
        if (seen(t)[i])
            tables_back(seen(t)[i] & 0x0000fffffffff000ull, shift - 9);
    frame_give(&the_frames, t);
}

int domain_end(struct domain *d) {
    set_entry(&streams[8 * d->device], 1);
    order(FORGET_ENTRY | (u64)d->device << 32, 1);
    order(FORGET_DOMAIN | (u64)d->number << 32, 0);
    if (!finish()) return 0;
    tables_back(d->top, 30);
    d->top = 0;
    return 1;
}

/* section 7.3: 32 bytes for each report */
int iommu_refused(struct refused *r) {
    if (!unit) return 0;
    u32 in = get(REPORTS_IN);
    if (((in ^ reports_out) & ((2 << REPORT_BITS) - 1)) == 0) return 0;
    const u64 *e = &reports[4 * (reports_out & ((1 << REPORT_BITS) - 1))];
    *r = (struct refused){ .device = (u16)(e[0] >> 32),
                           .reason = (u32)e[0] & 255,
                           .address = e[2] & ~(u64)(PAGE - 1) };
    /* The others are of the same moment, and are passed over. */
    reports_out = in & ((2 << REPORT_BITS) - 1);
    set(REPORTS_OUT, in);
    return 1;
}
