/* ring.c — see ring.h */
#include "ring.h"

static int count_begun(const struct ring_reader *r, u64 *begun) {
    return r->read(r->from, offsetof(struct events, begun), begun,
                   sizeof *begun) == sizeof *begun &&
           *begun >= r->next;
}

u64 ring_take(struct ring_reader *r, struct event *to, u64 room, int last) {
    u64 begun, good = 0;
    if (!count_begun(r, &begun)) return 0;
    if (begun - r->next > EVENTS) {
        r->lost += begun - r->next - EVENTS;
        r->next = begun - EVENTS;
    }
    u64 place = r->next % EVENTS;
    u64 n = MIN(MIN(begun - r->next, room), EVENTS - place);
    if (!n ||
        r->read(r->from, offsetof(struct events, ring) + place * sizeof *to, to,
                n * sizeof *to) != n * sizeof *to ||
        !count_begun(r, &begun))
        return 0;
    for (u64 i = 0; i < n; i++, r->next++) {
        /* The place may have been used again while we copied it. */
        int late = begun - r->next > EVENTS;
        int whole = event_number(&to[i]) == r->next + 1;
        if (whole)
            to[good++] = to[i];
        else if (late || last)
            r->lost++;
        else
            break; /* it is being written right now */
    }
    return good;
}
