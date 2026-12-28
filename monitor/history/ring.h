/* ring.h — take the events out of a ring (lib/kernel/events.h) that somebody
 * else is filling meanwhile. */
#pragma once
#include "../../lib/kernel/events.h"

struct ring_reader {
    /* copies bytes from this offset in the struct events; how many it could */
    u64 (*read)(const void *from, u64 offset, void *to, u64 bytes);
    const void *from;
    u64 next; /* so many events are behind us */
    u64 lost; /* of these, so many were overwritten before we came */
};

/* The next events, at most room. If nobody writes any more, last says so: then
 * one that is not complete will never be, and counts as lost. */
u64 ring_take(struct ring_reader *r, struct event *to, u64 room, int last);
