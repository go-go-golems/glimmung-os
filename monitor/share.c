/* share.c — see share.h */
#include "share.h"
#include "../abi/blocks.h"
#include "../arch/x86_64/apic.h"
#include "../lib/net/frames.h"
#include "../lib/usb/blocks.h"

static struct net_ring *ring;
static struct block_desk *desk;
static const struct nucleus *nucleus;
const u32 http_port = 80;

u64 share_start(struct region *r) {
    u64 pages = take_pages(r, SHARED_BYTES / PAGE);
    if (pages) ring = at(r, pages), desk = (void *)(ring + 1);
    return pages;
}

void share_begin(const struct nucleus *n) {
    nucleus = n;
    if (!ring) return;
    memset(ring, 0, PAGE);
    memset(desk, 0, PAGE);
    memcpy(ring->hardware, ethernet_address, sizeof ring->hardware);
}

int frame_for_others(const u8 *frame, u32 bytes, u32 port) {
    if (port == http_port || !ring || !nucleus || !nucleus->boot) return 0;
    struct ring_frame *f = ring_room(&ring->in, ring->in_frames);
    /* without room it gets lost, and TCP repeats it */
    if (!f || bytes > sizeof f->data) return 1;
    /* The adapter may be another one than when the nucleus began. */
    memcpy(ring->hardware, ethernet_address, sizeof ring->hardware);
    memcpy(f->data, frame, bytes);
    f->bytes = bytes;
    ring_written(&ring->in);
    send_interrupt(nucleus->boot->processors[0], TRAP_DEVICE);
    return 1;
}

void share_look(void) {
    struct ring_frame *f;
    u8 *room;
    /* The counters are written by a program, which may be broken. At most one
     * round of the ring, and never more bytes than a frame can have. */
    for (u32 i = 0; ring && i < RING_FRAMES &&
                    (f = ring_next(&ring->out, ring->out_frames)) &&
                    (room = ethernet_room()); i++) {
        u32 bytes = __atomic_load_n(&f->bytes, __ATOMIC_RELAXED);
        if (bytes >= 60 - 4 - 14 && bytes <= FRAME) {
            memcpy(room, f->data, bytes);
            ethernet_send(bytes);
        }
        ring_read(&ring->out);
    }
    if (desk && nucleus && nucleus->boot &&
        blocks_look(desk) & BLOCKS_CARD)
        send_interrupt(nucleus->boot->processors[0], TRAP_DEVICE);
}
