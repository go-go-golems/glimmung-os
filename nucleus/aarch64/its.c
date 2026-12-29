/* its.c — which interrupts a device can cause, on AArch64: the rest of
 * ../device/iommu.h. The numbers of sections are those of Arm's "GIC Architecture
 * Specification", version 3.
 *
 * The ITS is the part of the interrupt controller that devices write to. With each
 * write it hears which device it was. It has a table for each device, and ours have
 * one line: number 0 of this device is this interrupt. Whatever else the device
 * writes leads to nothing. Interrupts that come in this way are called LPI, and
 * their numbers begin at 8192. */
#include "../device/iommu.h"
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/gic.h"
#include "../../arch/cpu.h"
#include "../../arch/device.h"
#include "../../lib/kernel/log.h"
#include "../memory/frames.h"

enum { CONTROL = 0x00, KIND = 0x08, ORDERS = 0x80, ORDERS_IN = 0x88,
       ORDERS_OUT = 0x90, TABLES = 0x100 }; /* section 12.19 */
/* All of its tables begin at a multiple of 64 KiB. An address in between is not
 * refused: the last bits are ignored, and it reads what is in front of ours. */
enum { ALIGNED = 16 }; /* pages, together 64 KiB */
/* memory that the caches of all processors have (InnerCache 7, Share 1) */
#define SHARED (7ull << 59 | 1ull << 10)
#define VALID (1ull << 63)
enum { FIRST_LPI = 8192, LPI_BITS = 14 };

static u64 *orders;
static u32 next, ready;     /* ready: 1 it works, 2 it does not */
static u64 target;          /* how it names the processor */
static u32 receiver;        /* which one that is */
static u8 *kinds;           /* a byte for each LPI: is it on? */
static u64 lines[LINES];    /* a page for the device's own table, or 0 */
static u16 devices[LINES];

static volatile u8 *at(u32 place) {
    return (volatile u8 *)(DIRECT + board.its + place);
}
static u64 *seen(u64 physical) { return (u64 *)(DIRECT + physical); }

/* ---- orders (section 5.3): 32 bytes each ---- */
static void order(u64 a, u64 b, u64 c) {
    enum { MOST = ALIGNED * PAGE / 32 };
    u64 *o = &orders[4 * next];
    o[0] = a, o[1] = b, o[2] = c, o[3] = 0;
    next = (next + 1) % MOST;
}
enum { SYNC = 0x05, DEVICE = 0x08, PROCESSOR = 0x09, LINE = 0x0a, READ_KIND = 0x0c,
       NO_LINE = 0x0f };
static int finish(void) {
    order(SYNC, 0, target);
    device_write64(at(ORDERS_IN), next * 32);
    for (u32 i = 0; i < 10000000; i++, relax())
        if ((device_read64(at(ORDERS_OUT)) & 0xfffe0) == next * 32) return 1;
    return 0;
}

/* The receiver's part of the GIC gets a byte for each LPI and a bit for each
 * one that waits (section 12.11). */
static int processor_ready(u64 part) {
    enum { CONTROL_LPI = 1, KINDS = 0x70, WAITING = 0x78 };
    volatile u8 *p = (volatile u8 *)(DIRECT + part);
    u64 k = frames_take(&the_frames, 2), w = frames_take(&the_frames, ALIGNED);
    if (!k || !w) return 0;
    kinds = (u8 *)seen(k);
    memset(kinds, 0, 2 * PAGE);
    memset(seen(w), 0, ALIGNED * PAGE);
    /* A nucleus before us may have used it. Bit 1: it can be switched off again */
    if (device_read(p) & CONTROL_LPI) return 0; /* others.c could not do that */
    device_write64(p + KINDS, k | 7ull << 7 | 1 << 10 | (LPI_BITS - 1));
    device_write64(p + WAITING, w | 7ull << 7 | 1 << 10 | 1ull << 62);
    device_write(p, device_read(p) | CONTROL_LPI);
    everybody_sees();
    return (device_read(p) & CONTROL_LPI) != 0;
}

static int start(u32 processor) {
    enum { FOR_DEVICES = 1, FOR_PROCESSORS = 4 };
    u64 part = gic_part_of(processor);
    if (!board.its || !part) return 0;
    volatile u8 *p = (volatile u8 *)(DIRECT + part);
    u64 kind = device_read64(at(KIND));
    device_write(at(CONTROL), 0);
    for (u32 i = 0; !(device_read(at(CONTROL)) >> 31); i++, relax())
        if (i > 10000000) return 0;
    if (!processor_ready(part)) return 0;
    /* It asks for tables, each with a kind. 64 KiB are enough for the 256 devices
     * of the first bus, and some know no smaller pages. */
    for (u32 i = 0; i < 8; i++) {
        u64 wants = device_read64(at(TABLES + 8 * i)), what = wants >> 56 & 7;
        if (what != FOR_DEVICES && what != FOR_PROCESSORS) continue;
        u64 t = frames_take(&the_frames, ALIGNED);
        if (!t) return 0;
        memset(seen(t), 0, ALIGNED * PAGE);
        device_write64(at(TABLES + 8 * i), VALID | SHARED | t | 2 << 8);
        if ((device_read64(at(TABLES + 8 * i)) >> 8 & 3) != 2) {
            log("nucleus: the ITS does not take pages of 64 KiB\n");
            return 0;
        }
    }
    u64 q = frames_take(&the_frames, ALIGNED), taken = 0xffffffff000;
    if (!q) return 0;
    orders = seen(q);
    memset(orders, 0, ALIGNED * PAGE);
    device_write64(at(ORDERS), VALID | SHARED | q | (ALIGNED - 1));
    if ((device_read64(at(ORDERS)) & taken) != q) {
        log("nucleus: the ITS reads its orders elsewhere\n");
        return 0;
    }
    device_write64(at(ORDERS_IN), 0);
    device_write(at(CONTROL), 1);
    /* Bit 19: it names a processor by the address of its part, and otherwise by the
     * number that is in there. */
    target = kind >> 19 & 1 ? part : (device_read64(p + 8) >> 8 & 0xffff) << 16;
    order(PROCESSOR, 0, VALID | target);
    return finish();
}

/* The device writes 0 to the register GITS_TRANSLATER. smmu.c shows it the page. */
u32 interrupt_address(u32 n) {
    (void)n;
    return 0xfee00040;
}

int interrupt_allow(u32 n, u16 device, u32 trap, u32 processor) {
    if (!ready) ready = start(receiver = processor) ? 1 : 2;
    /* All of them go to one processor, as device.c wants it. */
    if (ready != 1 || n >= LINES || lines[n] || processor != receiver)
        return 0;
    u64 t = frame_take(&the_frames), lpi = FIRST_LPI + trap - TRAP_DEVICE;
    if (!t) return 0;
    memset(seen(t), 0, PAGE);
    lines[n] = t;
    devices[n] = device;
    enum { ON = 1, SECURE_NOT = 2, PRIORITY = 0x80 };
    __atomic_store_n(&kinds[lpi - FIRST_LPI], PRIORITY | SECURE_NOT | ON,
                     __ATOMIC_RELEASE);
    everybody_sees();
    u64 who = (u64)device << 32;
    order(DEVICE | who, 0, VALID | t); /* numbers of one bit: 0 and 1 */
    order(LINE | who, lpi << 32, 0);
    order(READ_KIND | who, 0, 0);
    return finish();
}
int interrupt_forbid(u32 n) {
    if (n >= LINES || !lines[n]) return 1;
    u64 who = (u64)devices[n] << 32;
    order(NO_LINE | who, 0, 0);
    order(DEVICE | who, 0, 0);
    if (!finish()) return 0;
    frame_give(&the_frames, lines[n]);
    lines[n] = 0;
    return 1;
}
