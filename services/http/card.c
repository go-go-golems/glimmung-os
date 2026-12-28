/* card.c — the network card of abi/ring.h for lib/net. */
#include "../../programs/lib/program.h"
#include "../../abi/ring.h"
#include "../../lib/net/frames.h"

static struct net_ring *const card = (void *)PROGRAM_NET;
static int holding;
u8 ethernet_address[6];
const u32 http_port = 8080;

const u8 *ethernet_receive(u32 *bytes) {
    if (holding) ring_read(&card->in); /* the one of the last call */
    struct ring_frame *f = ring_next(&card->in, card->in_frames);
    holding = f != 0;
    if (!f) return 0;
    memcpy(ethernet_address, card->hardware, sizeof ethernet_address);
    *bytes = MIN(f->bytes, FRAME);
    return f->data;
}
u8 *ethernet_room(void) {
    struct ring_frame *f = ring_room(&card->out, card->out_frames);
    return f ? f->data : 0;
}
i64 driver_signal; /* 0: the driver looks by itself */
void ethernet_send(u32 bytes) {
    card->out_frames[card->out.written % RING_FRAMES].bytes = bytes;
    ring_written(&card->out);
    if (driver_signal) call(CALL_SIGNAL, (u64)driver_signal, 0, 0, 0);
}
int frame_for_others(const u8 *frame, u32 bytes, u32 port) { return 0; }
