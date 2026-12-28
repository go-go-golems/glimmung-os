/* endpoint.h — messages between programs. An endpoint is a queue. Whoever sends
 * does not name a program, and whoever may take out of it can change while
 * requests wait there.
 *
 * A request is in one state at a time:
 *
 *   QUEUED --take--> TAKEN --reply--> ANSWERED
 *      |               |
 *      v               v
 *   EXPIRED         UNKNOWN    its time is over, or whoever took it has ended
 *
 * The nucleus never gives a request to a second receiver after it was taken. It
 * cannot know what the first one has done with it. */
#pragma once
#include "../execution/process.h"

struct request {
    u64 number; /* never used again; 0: this place is free */
    enum { QUEUED, TAKEN, ANSWERED, GONE_UNSEEN, GONE_UNKNOWN } state;
    u32 bytes;
    u64 until; /* ticks */
    /* the question, and later the answer. They are the client's */
    u64 frames[MESSAGE / PAGE];
    u32 pages, unused;
    struct process *client, *taker;
    struct endpoint *at;
    struct request *next;
};
struct endpoint {
    struct object object;
    struct process *receiver;
    struct request *first, *last;
};
enum { ENDPOINTS = 64, REQUESTS = 256 };
extern struct request the_requests[REQUESTS];

i64 endpoint_create(struct process *p);
void endpoint_bind(struct endpoint *e, struct process *receiver);

/* These are the calls of the same names. from and to are the program's. */
i64 request_send(struct process *p, struct endpoint *e, u64 from, u64 bytes,
                 u64 until, u64 room);
i64 request_collect(struct process *p, u64 number, u64 to, u64 room);
i64 request_take(struct process *p, struct endpoint *e, u64 to, u64 room,
                 u64 taken_to);
i64 request_reply(struct process *p, u64 number, u64 from, u64 bytes);

/* one of its requests that has its end, or 0 */
u64 request_ended(const struct process *p);
/* a handle of its for an endpoint from which it could take now, or 0 */
i64 endpoint_has(struct process *p);

/* Ends those whose time is over. The time of the next one, or FOR_EVER. */
u64 requests_look(u64 now);
/* This process has ended. */
void requests_forget(struct process *p);
