/* events.c — see events.h */
#include "events.h"
#if defined(__aarch64__)
#include "../../arch/aarch64/arm.h"
#else
#include "../../arch/x86_64/cpu.h"
#endif

struct events the_events;

const char *const event_names[EVENT_KINDS] = {
    [0] = "unknown",          [EVENT_START] = "start",
    [EVENT_FRAMES] = "frames", [EVENT_TAKE] = "take",
    [EVENT_GIVE] = "give",    [EVENT_TRIAL] = "trial",
    [EVENT_TRAP] = "trap",    [EVENT_END] = "end",
    [EVENT_BEGIN] = "begin",  [EVENT_OVER] = "over",
    [EVENT_RUN] = "run",      [EVENT_SEND] = "send",
    [EVENT_TOOK] = "took",    [EVENT_REPLY] = "reply",
    [EVENT_FATE] = "fate",
};

void event(enum event_kind kind, u64 a, u64 b) { event_by(0, kind, a, b); }

void event_by(u32 process, enum event_kind kind, u64 a, u64 b) {
    u64 n = __atomic_fetch_add(&the_events.begun, 1, __ATOMIC_ACQ_REL);
    u32 processor;
    struct event e = { .ticks = ticks_and_processor(&processor), .a = a, .b = b,
                       .kind = (u16)kind, .process = process };
    e.processor = (u16)processor;
    e.seal = n + 1;
    e.seal = event_number(&e);
    the_events.ring[n % EVENTS] = e;
}
