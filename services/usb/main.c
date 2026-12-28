/* main.c — the USB driver as a program. The files in lib/usb are the same as in
 * the monitor. It serves the network card of abi/ring.h, so http does not know
 * the difference.
 *
 * Its argument has the handles that init gave it: the controller, and the
 * signal for whoever reads the ring or waits for a card. Both counters of the
 * ring are in shared memory. So if this program ends, the next one goes on
 * where it was. */
#include "../../abi/blocks.h"
#include "../../arch/x86_64/cpu.h"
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
 * itself again and again, whatever is on its way. */
static int foreign, short_life;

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
    wrong = ethernet_start();
    if (!wrong)
        memcpy(card->hardware, ethernet_address, sizeof card->hardware);
    return wrong;
}

i64 program(u64 argument) {
    i64 device = (i64)(argument & 0xffffffff);
    signal_ = (i64)(argument >> 32);
    if (call(CALL_DEVICE_REGISTERS, (u64)device, (u64)REGISTERS, 0, 0) <= 0 ||
        call(CALL_DEVICE_MEMORY, (u64)device, (u64)MEMORY, ROOM, 0))
        return 1;
    char how[16] = "";
    setting((const char *)PROGRAM_SETTINGS, "usb", how, sizeof how);
    foreign = same_text(how, "foreign");
    short_life = same_text(how, "short");
    u64 n = now(), t = ticks();
    rest(10 * MS);
    u64 each = (ticks() - t) * MS / (now() - n);
    const char *said = 0;
    for (;;) {
        enum { SECOND = 1000, WITH_A_CARD = 30 };
        const char *wrong = begin(each);
        if (wrong && wrong != said) say("no network: %s", wrong);
        if (!wrong) say("the network is there");
        said = wrong;
        int reader = !storage_start();
        u64 begun = now(), busy = begun, checked = 0;
        for (;;) {
            u64 time = now();
            if (short_life && time - n > 700ull * MS) return 2;
            int blocks = blocks_look(desk);
            if (blocks & BLOCKS_CARD) call(CALL_SIGNAL, (u64)signal_, 0, 0, 0);
            if ((!wrong && pass_on()) || blocks) busy = time;
            if (time - checked > SECOND * (u64)MS) {
                if (!wrong) ethernet_check();
                if (reader && !storage_blocks()) storage_card();
                checked = time;
            }
            if (!wrong && ethernet_lost()) break;
            /* Without an adapter we look for one by starting the controller
             * again. That interrupts the store, so with a card we do it less
             * often. */
            if (wrong && time - begun > (storage_blocks() ? WITH_A_CARD : 1) *
                                            SECOND * (u64)MS)
                break;
            /* While something moves, more of it is likely to come. */
            rest(time - busy < 20 * MS ? 50000 : MS);
        }
        rest(100 * MS);
    }
}
