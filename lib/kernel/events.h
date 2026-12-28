/* events.h — what a kernel does, as a list of small structures. The log is for
 * people. These are for a program that counts and compares them.
 *
 * They go into an array of a fixed size, a ring: after its last place comes the
 * first one again. Whoever wants to keep them has to copy them in time. Nobody
 * waits for a reader, and a reader finds out what it has missed. */
#pragma once
#include "../base/base.h"

enum event_kind { /*         a                        b */
    EVENT_START = 1, /*      processors               */
    EVENT_FRAMES,    /*      free frames              all frames */
    EVENT_TAKE,      /*      the frame's address      frames that are free now */
    EVENT_GIVE,      /*      the same                 the same */
    EVENT_TRIAL,     /*      its function             */
    EVENT_TRAP,      /*      the instruction          the trap's number */
    EVENT_END,
    /* programs; "process" is the one that it is about */
    EVENT_BEGIN,     /*      its creator, 0: nucleus  pages that it may have */
    EVENT_OVER,      /*      how, see process_report  its result */
    EVENT_RUN,       /* it gets the processor */
    EVENT_SEND,      /*      the request              bytes */
    EVENT_TOOK,      /*      the request              the client */
    EVENT_REPLY,     /*      the request              bytes */
    EVENT_FATE,      /*      the request              1: somebody had taken it */
    EVENT_KINDS
};
extern const char *const event_names[EVENT_KINDS];

struct event {
    u64 seal; /* see event_number() */
    u64 ticks;
    u64 a, b;
    u16 kind, processor;
    u32 process; /* 0: the kernel itself */
};

/* The number of this event, 1 for the first one of a kernel's life. The seal is
 * the number mixed with everything else in it. So the result is wrong as long
 * as the event is not complete, and also if it is a mixture of two. That
 * happens when a processor is held up in the middle of event() for so long that
 * the others have gone once around the ring: it then writes the rest of its
 * old event over a new one. */
static inline u64 event_number(const struct event *e) {
    return e->seal ^ e->ticks ^ e->a ^ e->b ^
           ((u64)e->kind << 48 | (u64)e->processor << 32 |
            e->process);
}

enum { EVENTS = 4096 };
struct events {
    u64 begun; /* so many events; it grows before a place is written */
    struct event ring[EVENTS];
};
extern struct events the_events;

/* Several processors may call it at the same time, also from an interrupt. */
void event(enum event_kind kind, u64 a, u64 b);
void event_by(u32 process, enum event_kind kind, u64 a, u64 b);
