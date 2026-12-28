/* ring.h — a network card made of memory. Whoever drives the real adapter and a
 * program that wants to use the network share these pages. Each direction is a
 * ring of frames with one writer and one reader, and both only count upwards.
 * The counters are read and written as a whole, and after the frame that they
 * are about.
 *
 * After it has written, the driver interrupts the program. If the driver is a
 * program as well, there is also a signal for it. The monitor looks by itself.
 */
#pragma once
#include "calls.h"

enum { RING_FRAMES = 64, RING_FRAME = 2048 - 8 };
struct ring_frame {
    u32 bytes, unused;
    u8 data[RING_FRAME];
};
struct frame_ring {
    u32 written, unused[15]; /* by the writer; a cache line for each counter */
    u32 read, unused2[15];   /* by the reader */
};
struct net_ring {
    struct frame_ring in, out; /* as the program sees it */
    u8 hardware[6], unused[PAGE - 2 * sizeof(struct frame_ring) - 6];
    struct ring_frame in_frames[RING_FRAMES], out_frames[RING_FRAMES];
};
_Static_assert(sizeof(struct net_ring) % PAGE == 0, "whole pages are shared");

/* the place for the next frame, or 0: the ring is full */
static inline struct ring_frame *ring_room(const struct frame_ring *r,
                                           struct ring_frame *frames) {
    u32 read = __atomic_load_n(&r->read, __ATOMIC_ACQUIRE);
    return r->written - read < RING_FRAMES ? &frames[r->written % RING_FRAMES]
                                           : 0;
}
static inline void ring_written(struct frame_ring *r) {
    __atomic_store_n(&r->written, r->written + 1, __ATOMIC_RELEASE);
}
/* the oldest frame that nobody has read, or 0 */
static inline struct ring_frame *ring_next(const struct frame_ring *r,
                                           struct ring_frame *frames) {
    u32 written = __atomic_load_n(&r->written, __ATOMIC_ACQUIRE);
    return written != r->read ? &frames[r->read % RING_FRAMES] : 0;
}
static inline void ring_read(struct frame_ring *r) {
    __atomic_store_n(&r->read, r->read + 1, __ATOMIC_RELEASE);
}
