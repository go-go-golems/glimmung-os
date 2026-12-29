/* main.c — the USB driver as a program. The files in lib/usb are the same as in
 * the monitor. It serves the network card of abi/ring.h, so http does not know
 * the difference.
 *
 * Its argument has the handles that init gave it: the controller, and the
 * signal for whoever reads the ring or waits for a card. Both counters of the
 * ring are in shared memory. So if this program ends, the next one goes on
 * where it was. */
#include "../../abi/blocks.h"
#include "../../arch/cpu.h"
#include "../../lib/usb/blocks.h"
#include "../../lib/usb/ethernet.h"
#include "../../lib/usb/storage.h"
#include "../../programs/lib/program.h"

enum { ROOM = 4 << 20 };
#define REGISTERS ((void *)0x50000000)
#define MEMORY ((void *)0x40000000)
static struct net_ring *const card = (void *)PROGRAM_NET;
static struct block_desk *const desk = (void *)PROGRAM_BLOCKS;
static i64 signal_;

/* Moves frames both ways. How many. */
static u32 pass_on(void) {
    struct ring_frame *f;
    const u8 *frame;
    u8 *room;
    u32 bytes, in = 0, out = 0;
    usb_look();
    while ((frame = ethernet_receive(&bytes))) {
        f = ring_room(&card->in, card->in_frames);
        if (!f || bytes > sizeof f->data) continue; /* lost; TCP repeats it */
        memcpy(f->data, frame, bytes);
        f->bytes = bytes;
        ring_written(&card->in);
        in++;
    }
    if (in) call(CALL_SIGNAL, (u64)signal_, 0, 0, 0);
    while ((f = ring_next(&card->out, card->out_frames)) &&
           (room = ethernet_room())) {
        bytes = MIN(f->bytes, FRAME);
        memcpy(room, f->data, bytes);
        ethernet_send(bytes);
        ring_read(&card->out);
        out++;
    }
    return in + out;
}

/* For tests, the settings can ask for a driver that is wrong. usb=foreign: it
 * gives the controller addresses that are not its own. usb=short: it ends by
 * itself again and again, whatever is on its way. usb=interrupt and
 * usb=line: see below. */
static int foreign, short_life;
static u32 interrupt_at; /* 0: it causes none */

/* A write of 4 bytes to FEE00000 is an interrupt, and the bytes say which. A
 * USB device describes itself, and that begins with 12 01 00 02. So this asks
 * for the first 4 bytes, and lets the controller put them there: interrupt 12,
 * which is 18, a machine check. The simulator lets it pass (QEMU 8.2.2 to
 * 10.1), and the nucleus ends. The laptop's IOMMU has refused the same from its
 * SSD.
 *
 * usb=line: it writes to where line 7 of the table is named, which belongs to
 * nobody. The simulator refuses that as well.
 *
 * usb=bell: on AArch64 the register for interrupts is at FEE00040. The bytes are
 * the number of a line, and this one the device does not have. */
static int any(struct device *d) { return 1; }
static void cause_interrupt(u32 address) {
    struct device *d = device_find(any);
    if (!d) return;
    u8 *data = d->data;
    say("the controller shall write to %x", address);
    d->data = (u8 *)(u64)address;
    device_ask(d, 0x80, GET_DESCRIPTOR, DEVICE_DESCRIPTION << 8, 0, 4);
    d->data = data;
}

static const char *begin(u64 ticks_per_ms) {
    struct region r = { (u64)MEMORY, (u64)MEMORY + ROOM, 0 };
    if (foreign) {
        /* memory from 256 MiB on, which belongs to others */
        r.seen_at = (u64)MEMORY - (256 << 20);
        r.next -= r.seen_at, r.end -= r.seen_at;
    }
    storage_forget();
    const char *wrong = usb_controller_start(REGISTERS, &r, ticks_per_ms);
    if (wrong) return wrong;
    devices_list();
    if (interrupt_at) cause_interrupt(interrupt_at);
    wrong = ethernet_start();
    if (!wrong)
        memcpy(card->hardware, ethernet_address, sizeof card->hardware);
    return wrong;
}

/* With usb=count it says how often it was woken, once in 5 seconds, and how often
 * by the controller. The others are signals from other programs, and the clock. */
static void count(u64 time, int by_controller) {
    static u64 begun;
    static u32 woken, interrupted;
    if (!begun) begun = time;
    woken++;
    interrupted += (u32)by_controller;
    if (time - begun < 5000ull * MS) return;
    say("woken %u times in %llu ms, %u by the controller", woken,
        (time - begun) / MS, interrupted);
    begun = time;
    woken = interrupted = 0;
}

i64 program(u64 argument) {
    /* init has granted us these: the controller, the signal for the others, and
     * theirs for us. It is reported by wait() like an interrupt. */
    i64 device = (i64)(argument & 0xffffffff);
    signal_ = (i64)(argument >> 32);
    if (call(CALL_DEVICE_REGISTERS, (u64)device, (u64)REGISTERS, 0, 0) <= 0 ||
        call(CALL_DEVICE_MEMORY, (u64)device, (u64)MEMORY, ROOM, 0))
        return 1;
    i64 interrupt = call(CALL_DEVICE_INTERRUPT, (u64)device, 0, 0, 0);
    if (interrupt < 0) return 3;
    char how[16] = "";
    setting((const char *)PROGRAM_SETTINGS, "usb", how, sizeof how);
    foreign = same_text(how, "foreign");
    short_life = same_text(how, "short");
    interrupt_at = same_text(how, "interrupt") ? 0xfee00000
                   : same_text(how, "bell")    ? 0xfee00040
                   : same_text(how, "line")    ? 0xfee00000 | 7 << 5 | 1 << 4
                                               : 0;
    int counts = same_text(how, "count");
    u64 n = now(), t = ticks();
    rest(10 * MS);
    u64 each = (ticks() - t) * MS / (now() - n);
    const char *said = 0;
    for (;;) {
        const u64 second = 1000ull * MS;
        const char *wrong = begin(each);
        if (wrong && wrong != said) say("no network: %s", wrong);
        if (!wrong) say("the network is there");
        said = wrong;
        int reader = !storage_start();
        u64 begun = now(), checked = 0;
        usb_interrupts_on();
        for (;;) {
            u64 time = now();
            if (short_life && time - n > 700ull * MS) return 2;
            int blocks = blocks_look(desk);
            if (blocks & BLOCKS_CARD) call(CALL_SIGNAL, (u64)signal_, 0, 0, 0);
            if (!wrong) pass_on();
            if (time - checked > second) {
                if (!wrong) ethernet_check();
                if (reader && !storage_blocks()) storage_card();
                checked = time;
                continue; /* these may have taken events of others */
            }
            if (!wrong && ethernet_lost()) break;
            /* Without an adapter we look for one by starting the controller
             * again. That interrupts the store, so with a card we do it less
             * often. */
            if (wrong && time - begun > (storage_blocks() ? 30 : 1) * second)
                break;
            struct happening h;
            /* It ends by the clock. If a frame woke it first, it would end with
             * that frame each time. */
            wait(short_life ? MIN(n + 700 * MS + 1, checked + second + MS)
                            : checked + second + MS, &h);
            int by_controller = h.kind == INTERRUPT_CAME && h.which == interrupt;
            if (counts) count(now(), by_controller);
            if (by_controller) usb_interrupted();
        }
        rest(100 * MS);
    }
}
