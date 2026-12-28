/* endpoint.c — see endpoint.h */
#include "endpoint.h"
#include "../../lib/kernel/events.h"
#include "../memory/frames.h"

static struct endpoint endpoints[ENDPOINTS];
struct request the_requests[REQUESTS];

/* ---- requests ---- */
static struct request *find(u64 number) {
    struct request *r = &the_requests[number % REQUESTS];
    return number && r->number == number ? r : 0;
}

/* Its number says its place. So a number is left out if its place is in use. */
static struct request *new_request(void) {
    static u64 last;
    for (u32 i = 0; i < REQUESTS; i++) {
        struct request *r = &the_requests[++last % REQUESTS];
        if (r->number) continue;
        *r = (struct request){ .number = last };
        return r;
    }
    return 0;
}

static void free_request(struct request *r) {
    r->client->requests--;
    while (r->pages) space_return(&r->client->space, r->frames[--r->pages]);
    r->number = 0;
}

/* Copies between the request's pages and a program. 0: it has no such memory. */
static int copy_in(struct request *r, struct process *p, u64 from, u64 bytes) {
    for (u32 i = 0; i * (u64)PAGE < bytes; i++)
        if (!space_read(&p->space, from + i * (u64)PAGE,
                        (void *)(DIRECT + r->frames[i]),
                        MIN(PAGE, bytes - i * (u64)PAGE)))
            return 0;
    return 1;
}
static int copy_out(const struct request *r, struct process *p, u64 to) {
    for (u32 i = 0; i * (u64)PAGE < r->bytes; i++)
        if (!space_write(&p->space, to + i * (u64)PAGE,
                         (void *)(DIRECT + r->frames[i]),
                         MIN(PAGE, r->bytes - i * (u64)PAGE)))
            return 0;
    return 1;
}

static void leave_queue(struct request *r) {
    struct endpoint *e = r->at;
    struct request **p = &e->first, *before = 0;
    while (*p != r) before = *p, p = &before->next;
    *p = r->next;
    if (e->last == r) e->last = before;
}

static void ends(struct request *r, u32 state) {
    r->state = state;
    r->taker = 0;
    r->client->news = 1;
    if (state != ANSWERED)
        event_by(r->client->number, EVENT_FATE, r->number,
                 state == GONE_UNKNOWN);
}

/* its time is over */
static void retire(struct request *r) {
    if (r->state == QUEUED) {
        leave_queue(r);
        ends(r, GONE_UNSEEN);
    } else
        ends(r, GONE_UNKNOWN);
}

u64 requests_look(u64 now) {
    u64 next = FOR_EVER;
    for (u32 i = 0; i < REQUESTS; i++) {
        struct request *r = &the_requests[i];
        if (!r->number || r->state > TAKEN) continue;
        if (r->until <= now)
            retire(r);
        else
            next = MIN(next, r->until);
    }
    return next;
}

i64 request_send(struct process *p, struct endpoint *e, u64 from, u64 bytes,
                 u64 until, u64 room) {
    if (bytes > MESSAGE || room > MESSAGE) return TOO_LARGE;
    struct request *r = p->requests < REQUESTS_EACH ? new_request() : 0;
    if (!r) return NO_ROOM;
    r->client = p;
    p->requests++;
    /* The room for the answer is there before anybody begins to work on it. */
    u64 pages = ROUND_UP(MAX(MAX(bytes, room), 1), PAGE) / PAGE;
    i64 bad = 0;
    while (!bad && r->pages < pages)
        if ((r->frames[r->pages] = space_borrow(&p->space)))
            r->pages++;
        else
            bad = NO_ROOM;
    if (!bad && !copy_in(r, p, from, bytes)) bad = BAD_ADDRESS;
    if (bad) {
        free_request(r);
        return bad;
    }
    r->state = QUEUED;
    r->bytes = (u32)bytes;
    r->until = until;
    r->at = e;
    if (e->last)
        e->last->next = r;
    else
        e->first = r;
    e->last = r;
    if (e->receiver) e->receiver->news = 1;
    event_by(p->number, EVENT_SEND, r->number, bytes);
    return (i64)r->number;
}

i64 request_take(struct process *p, struct endpoint *e, u64 to, u64 room,
                 u64 taken_to) {
    struct request *r = e->first;
    if (e->receiver != p) return NOT_ALLOWED;
    if (!r) return NOT_YET;
    if (r->bytes > room) return TOO_LARGE;
    const struct taken t = { r->number, r->client->number, 0 };
    /* first everything that can fail */
    if (!copy_out(r, p, to) || !space_write(&p->space, taken_to, &t, sizeof t))
        return BAD_ADDRESS;
    leave_queue(r);
    r->state = TAKEN;
    r->taker = p;
    event_by(p->number, EVENT_TOOK, r->number, r->client->number);
    return r->bytes;
}

i64 request_reply(struct process *p, u64 number, u64 from, u64 bytes) {
    struct request *r = find(number);
    if (!r || r->state != TAKEN || r->taker != p) return NO_SUCH_REQUEST;
    if (bytes > r->pages * (u64)PAGE) return TOO_LARGE;
    if (!copy_in(r, p, from, bytes)) return BAD_ADDRESS;
    r->bytes = (u32)bytes;
    ends(r, ANSWERED);
    event_by(p->number, EVENT_REPLY, number, bytes);
    return 0;
}

i64 request_collect(struct process *p, u64 number, u64 to, u64 room) {
    struct request *r = find(number);
    if (!r || r->client != p) return NO_SUCH_REQUEST;
    if (r->state <= TAKEN) return NOT_YET;
    i64 result = r->state == GONE_UNSEEN    ? EXPIRED
                 : r->state == GONE_UNKNOWN ? UNKNOWN
                                            : (i64)r->bytes;
    if (r->state == ANSWERED) {
        if (r->bytes > room) return TOO_LARGE;
        if (!copy_out(r, p, to)) return BAD_ADDRESS;
    }
    free_request(r);
    return result;
}

u64 request_ended(const struct process *p) {
    for (u32 i = 0; p->requests && i < REQUESTS; i++)
        if (the_requests[i].number && the_requests[i].client == p &&
            the_requests[i].state > TAKEN)
            return the_requests[i].number;
    return 0;
}

/* ---- endpoints ---- */
i64 endpoint_create(struct process *p) {
    for (u32 i = 0; i < ENDPOINTS; i++) {
        struct endpoint *e = &endpoints[i];
        if (e->object.kind) continue;
        *e = (struct endpoint){ .object.kind = ENDPOINT, .receiver = p };
        i64 h = handle_new(p, &e->object, MAY_SEND | MAY_TAKE | MAY_MANAGE);
        if (h < 0) e->object.kind = NOTHING;
        return h;
    }
    return NO_ROOM;
}

void endpoint_bind(struct endpoint *e, struct process *receiver) {
    e->receiver = receiver;
    if (receiver) receiver->news = 1;
}

void endpoint_unused(struct object *o) {
    struct endpoint *e = (struct endpoint *)o;
    while (e->first) retire(e->first);
    *e = (struct endpoint){ 0 };
}

i64 endpoint_has(struct process *p) {
    for (u32 i = 0; i < ENDPOINTS; i++) {
        struct endpoint *e = &endpoints[i];
        i64 h = e->first && e->receiver == p
                    ? handle_of(p, &e->object, MAY_TAKE)
                    : 0;
        if (h) return h;
    }
    return 0;
}

void requests_forget(struct process *p) {
    for (u32 i = 0; i < ENDPOINTS; i++)
        if (endpoints[i].receiver == p) endpoints[i].receiver = 0;
    for (u32 i = 0; i < REQUESTS; i++) {
        struct request *r = &the_requests[i];
        if (!r->number) continue;
        if (r->client == p) {
            if (r->state == QUEUED) leave_queue(r);
            free_request(r);
        } else if (r->state == TAKEN && r->taker == p)
            ends(r, GONE_UNKNOWN);
    }
}
