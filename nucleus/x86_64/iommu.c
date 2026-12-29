/* iommu.c — see iommu.h. The section numbers are those of "Intel Virtualization
 * Technology for Directed I/O". The order of the steps is devloop's
 * (kernel/iommu.c at 945fc73), where it has worked on the laptop. */
#include "../device/iommu.h"
#include "../../arch/cpu.h"
#include "../../arch/device.h"
#include "../memory/frames.h"

const u64 iommu_bytes = PAGE;

enum { /* chapter 11 */
    CAN = 0x08, MORE = 0x10, COMMAND = 0x18, STATUS = 0x1c, ROOT = 0x20,
    FAULTS = 0x34, FAULT_INTERRUPT = 0x38, PROTECTED = 0x64,
    QUEUE_TAIL = 0x88, QUEUE = 0x90, LINE_TABLE = 0xb8
};
#define TRANSLATE (1u << 31)
enum { SET_ROOT = 1 << 30, USE_QUEUE = 1 << 26, USE_LINES = 1 << 25,
       SET_LINES = 1 << 24 };
enum { ORDERS = 256, READ = 1, WRITE = 2 };

static volatile u8 *unit;
static u64 *queue, *root, *lines;
static volatile u32 *answer; /* the unit writes here how far it is */
static u32 tail, asked, command, flush_needed, stuck;
static u32 levels; /* of tables: 3 or 4. The laptop's unit has only 4 */

static u32 get(u32 at) { return device_read(unit + at); }
static u64 get64(u32 at) { return device_read64(unit + at); }
static void set(u32 at, u32 v) { device_write(unit + at, v); }
static void set64(u32 at, u64 v) { device_write64(unit + at, v); }

/* Some units do not look into the caches of the processor when they read their
 * tables (bit 0 of MORE). Then each change has to go to memory. */
static void set_entry(u64 *entry, u64 v) {
    *(volatile u64 *)entry = v;
    if (flush_needed) to_memory(entry);
}
static u64 *seen(u64 physical) { return (u64 *)(DIRECT + physical); }
static u64 table(void) {
    u64 frame = frame_take(&the_frames);
    for (u32 i = 0; frame && i < PAGE / 8; i++) set_entry(&seen(frame)[i], 0);
    return frame;
}

static int becomes(u32 bit, u32 value) {
    for (u32 i = 0; i < 10000000; i++, relax())
        if ((get(STATUS) & bit) == value) return 1;
    return 0;
}
/* What somebody before us has left on. The queue is the last one. */
static int all_off(void) {
    static const u32 order[] = { TRANSLATE, USE_LINES, USE_QUEUE };
    command = get(STATUS) & (TRANSLATE | USE_LINES | USE_QUEUE);
    for (u32 i = 0; i < COUNT(order); i++) {
        u32 bit = order[i];
        if (!(command & bit)) continue;
        command &= ~bit;
        set(COMMAND, command);
        if (!becomes(bit, 0)) return 0;
    }
    return 1;
}

/* ---- orders to the unit (section 6.5.2) ---- */
static void order(u64 low, u64 high) {
    queue[2 * tail] = low;
    queue[2 * tail + 1] = high;
    tail = (tail + 1) % ORDERS;
}
/* Everything that it remembers of its tables is forgotten, and what devices
 * have begun is finished. 1 if it has said so. It is asked for the state of its
 * own memory, so no interrupt is needed. */
static int forget_all(void) {
    enum { CONTEXTS = 1, PAGES = 2, INTERRUPTS = 4, SAY = 5, ALL = 1 << 4,
           FINISH = 3 << 6, WRITE_IT = 1 << 5, IN_ORDER = 1 << 6 };
    if (stuck) return 0;
    order(CONTEXTS | ALL, 0);
    order(PAGES | ALL | FINISH, 0);
    order(INTERRUPTS, 0); /* all of them; it also lets them arrive (6.5.5) */
    order(SAY | WRITE_IT | IN_ORDER | (u64)++asked << 32, (u64)answer - DIRECT);
    everybody_sees();
    set64(QUEUE_TAIL, (u64)tail << 4);
    for (u32 i = 0; i < 10000000; i++, relax())
        if (*answer == asked) return 1;
    stuck = 1;
    return 0;
}

const char *iommu_start(volatile u8 *registers) {
    unit = registers;
    /* Bits 9 and 10: tables of three and of four levels. We need orders by a
     * queue, and no special care for writes (4) or for entries that were empty
     * before (7). */
    u64 can = get64(CAN);
    levels = can >> 10 & 1 ? 4 : can >> 9 & 1 ? 3 : 0;
    /* and a table for interrupts (3) with whole processor numbers (4) */
    enum { NEEDED = 1 << 1 | 1 << 3 | 1 << 4 };
    if (!levels || can & (1 << 4 | 1 << 7) ||
        (get64(MORE) & NEEDED) != NEEDED) {
        unit = 0;
        return "the unit is of a kind that we do not know";
    }
    if (!all_off()) return "it does not go off";
    flush_needed = !(get64(MORE) & 1);
    u64 q = table(), a = table(), r = table(), l = table();
    if (!q || !a || !r || !l) return "there is no memory for it";
    queue = seen(q);
    answer = (volatile u32 *)seen(a);
    root = seen(r);
    lines = seen(l);
    set(FAULT_INTERRUPT, 1u << 31); /* no interrupt for faults: we look */
    set64(QUEUE_TAIL, 0);
    set64(QUEUE, q);
    command = USE_QUEUE;
    set(COMMAND, command);
    if (!becomes(USE_QUEUE, USE_QUEUE)) return "its queue does not start";
    set64(ROOT, r);
    set(COMMAND, command | SET_ROOT);
    if (!becomes(SET_ROOT, SET_ROOT)) return "it does not take our table";
    /* 7 stands for 2^(7 + 1) = 256 lines. Bit 11: processors have numbers of 32
     * bits, as in apic.c. With it the unit refuses every interrupt that does
     * not name a line, and there is no other way around the table (section
     * 5.1.4). */
    _Static_assert(LINES == 1 << (7 + 1) && LINES * 16 == PAGE, "one page");
    set64(LINE_TABLE, l | 1 << 11 | 7);
    set(COMMAND, command | SET_LINES);
    return becomes(SET_LINES, SET_LINES) && forget_all()
               ? 0
               : "it does not take our table for interrupts";
}
const char *iommu_on(void) {
    command |= USE_LINES;
    set(COMMAND, command);
    if (!becomes(USE_LINES, USE_LINES)) return "it does not limit interrupts";
    set(COMMAND, command | TRANSLATE);
    if (!becomes(TRANSLATE, TRANSLATE)) return "it does not translate";
    command |= TRANSLATE;
    /* The firmware can have closed parts of the memory to all devices. */
    if (get(PROTECTED) & 1) set(PROTECTED, 0);
    return 0;
}
int iommu_works(void) { return unit && command & TRANSLATE && !stuck; }

/* ---- lines for interrupts (section 9.9) ---- */
/* The tables of a device do not count for addresses from FEE00000 on. */
u32 interrupt_address(u32 n) {
    enum { BY_TABLE = 1 << 4, WITH_BYTES = 1 << 3 };
    return 0xfee00000 | n << 5 | BY_TABLE | WITH_BYTES;
}
int interrupt_allow(u32 n, u16 device, u32 trap, u32 processor) {
    enum { VALID = 1, ONLY_THIS_DEVICE = 1 << 18 };
    if (n >= LINES) return 0;
    /* The first word makes it valid, so it is written last. */
    set_entry(&lines[2 * n + 1], ONLY_THIS_DEVICE | device);
    set_entry(&lines[2 * n], (u64)processor << 32 | trap << 16 | VALID);
    return forget_all();
}
int interrupt_forbid(u32 n) {
    set_entry(&lines[2 * n], 0);
    return forget_all();
}

/* ---- the tables of a device (sections 9.1, 9.3 and 9.8) ---- */
enum { PRESENT = 1, PASS = 2 << 2, ONLY_PASS = 255 };
/* the two words for a device, or 0 */
static u64 *context(u16 device) {
    u64 *bus = &root[2 * (device >> 8)];
    if (!(*bus & PRESENT)) {
        u64 contexts = table();
        if (!contexts) return 0;
        set_entry(bus, contexts | PRESENT);
    }
    return seen(*bus & ~(u64)(PAGE - 1)) + 2 * (device & 255);
}
/* The number of the domain, and how deep its tables are: 1 for three levels, 2
 * for four. */
static u64 second_word(u32 number) { return number << 8 | (levels - 2); }

int iommu_let_pass(u16 device) {
    u64 *entry = context(device);
    if (!entry || !(get64(MORE) >> 6 & 1)) return 0;
    set_entry(entry + 1, second_word(ONLY_PASS));
    set_entry(entry, PASS | PRESENT);
    return forget_all();
}

int domain_start(struct domain *d, u16 device, u16 number) {
    u64 *entry = context(device);
    *d = (struct domain){ .device = device, .number = number, .top = table() };
    if (!entry || !d->top) return 0;
    set_entry(entry + 1, second_word(number));
    set_entry(entry, d->top | PRESENT);
    return forget_all();
}

int domain_add(struct domain *d, u64 address, u64 frame) {
    u64 *t = seen(d->top);
    if (address >> DOMAIN_BITS) return 0;
    for (u32 shift = 3 + 9 * levels; shift > 12; shift -= 9) {
        u64 *entry = &t[address >> shift & 511];
        if (!*entry) {
            u64 next = table();
            if (!next) return 0;
            set_entry(entry, next | READ | WRITE);
        }
        t = seen(*entry & ~(u64)(PAGE - 1));
    }
    set_entry(&t[address >> 12 & 511], frame | READ | WRITE);
    return 1; /* it does not remember that something was missing (CM = 0) */
}

static void tables_back(u64 t, u32 shift) {
    for (u32 i = 0; shift > 12 && i < 512; i++)
        if (seen(t)[i]) tables_back(seen(t)[i] & ~(u64)(PAGE - 1), shift - 9);
    frame_give(&the_frames, t);
}

int domain_end(struct domain *d) {
    u64 *entry = context(d->device);
    set_entry(entry, 0);
    if (!forget_all()) return 0;
    tables_back(d->top, 3 + 9 * levels);
    d->top = 0;
    return 1;
}

int iommu_refused(struct refused *r) {
    enum { FIRST_FOR_INTERRUPTS = 0x20 };
    if (!unit || !(get(FAULTS) & 2)) return 0;
    /* the records of faults, 16 bytes each (section 11.4.14) */
    u32 at = (u32)(get64(CAN) >> 24 & 0x3ff) * 16;
    u32 i = get(FAULTS) >> 8 & 255;
    u64 low = get64(at + i * 16), high = get64(at + i * 16 + 8);
    r->device = (u16)high;
    r->reason = high >> 32 & 255;
    r->interrupt = r->reason >= FIRST_FOR_INTERRUPTS;
    r->address = r->interrupt ? 0 : low & ~(u64)(PAGE - 1);
    set(at + i * 16 + 12, 1u << 31); /* this one is read */
    set(FAULTS, 1);
    return (high >> 63) != 0;
}
