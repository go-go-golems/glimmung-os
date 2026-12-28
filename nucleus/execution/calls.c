/* calls.c — the calls of abi/calls.h. Every value comes from a program and may
 * be anything. */
#include "../../arch/call.h"
#include "../../arch/cpu.h"
#include "../../arch/paging.h"
#include "../../lib/kernel/log.h"
#include "../device/device.h"
#include "../device/interrupt.h"
#include "../ipc/endpoint.h"
#include "process.h"

struct process *process_new(struct process *creator, const char *name,
                            u32 most);
void process_starts(struct process *p, u64 entry, u64 stack, u64 argument);

static struct process *process_of(struct process *p, i64 handle, i64 *why) {
    struct object *o = handle_find(p, handle, PROCESS, MAY_MANAGE, why);
    return o ? (struct process *)((u8 *)o - offsetof(struct process, object))
             : 0;
}
static struct endpoint *endpoint_of(struct process *p, i64 handle, u32 rights,
                                    i64 *why) {
    return (struct endpoint *)handle_find(p, handle, ENDPOINT, rights, why);
}

static i64 log_line(struct process *p, u64 from, u64 bytes) {
    char line[LOG_LINE];
    if (bytes > sizeof line) return TOO_LARGE;
    if (!space_read(&p->space, from, line, bytes)) return BAD_ADDRESS;
    /* one line, and nothing in it that a terminal would obey */
    for (u64 i = 0; i < bytes; i++)
        if (line[i] < ' ' || line[i] > '~') line[i] = '?';
    log("%s: ", p->name);
    log_text(line, bytes);
    log_text("\n", 1);
    return 0;
}

static i64 create(struct process *p, u64 name_at, u64 bytes, u64 most) {
    char name[24] = "";
    if (!bytes || bytes >= sizeof name) return TOO_LARGE;
    if (!space_read(&p->space, name_at, name, bytes)) return BAD_ADDRESS;
    struct process *child = process_new(p, name, (u32)MIN(most, 1u << 20));
    if (!child) return NO_ROOM;
    i64 h = handle_new(p, &child->object, MAY_MANAGE);
    if (h < 0) process_unused(child);
    return h;
}

/* If this fails in the middle, what was added stays. The caller will stop the
 * process. */
static i64 add_memory(struct process *p, u64 order_at) {
    struct memory_order m;
    i64 why;
    if (!space_read(&p->space, order_at, &m, sizeof m)) return BAD_ADDRESS;
    struct process *child = process_of(p, m.process, &why);
    if (!child) return why;
    if (child->thread != THREAD_NEW) return WRONG_STATE;
    if (m.address % PAGE || m.address >= PROGRAM_END || !m.bytes ||
        m.bytes > PROGRAM_END - m.address || m.from_bytes > m.bytes ||
        (m.may_write && m.may_run))
        return BAD_ADDRESS;
    for (u64 at = 0; at < m.bytes; at += PAGE) {
        void *page = space_add(&child->space, m.address + at,
                               (m.may_write ? MAP_WRITE : 0) |
                                   (m.may_run ? 0 : MAP_NO_RUN));
        if (!page) return NO_ROOM;
        if (at < m.from_bytes &&
            !space_read(&p->space, m.from + at, page,
                        MIN(PAGE, m.from_bytes - at)))
            return BAD_ADDRESS;
        if (m.may_run) code_ready(page, PAGE);
    }
    return 0;
}

static i64 ask(struct process *p, i64 handle, u64 to) {
    i64 why;
    struct process *child = process_of(p, handle, &why);
    if (!child) return why;
    struct process_report r = child->report;
    r.pages = child->space.pages;
    if (child->thread != THREAD_ENDED)
        r.nanoseconds = ticks_ns(child->used);
    if (!space_write(&p->space, to, &r, sizeof r)) return BAD_ADDRESS;
    if (child->thread == THREAD_ENDED && child->creator == p) child->told = 1;
    return 0;
}

static int in_a_program(u64 address, u64 bytes) {
    return address % PAGE == 0 && bytes && bytes % PAGE == 0 &&
           address < PROGRAM_END && bytes <= PROGRAM_END - address;
}
/* More than its limit allows is refused as a whole. Otherwise a program that
 * asks until it is refused would have no page left for its messages. */
static i64 more_memory(struct process *p, u64 address, u64 bytes) {
    if (!in_a_program(address, bytes)) return BAD_ADDRESS;
    if (bytes / PAGE > p->space.most - p->space.pages) return NO_ROOM;
    for (u64 at = 0; at < bytes; at += PAGE)
        if (!space_add(&p->space, address + at, MAP_WRITE | MAP_NO_RUN))
            return NO_ROOM;
    return 0;
}

static i64 for_devices(struct process *p, u64 number, u64 a, u64 b, u64 c) {
    i64 why;
    struct object *o;
    switch (number) {
    case CALL_MEMORY_KEEP:
        if (p->creator || p->number != 1) return NOT_ALLOWED;
        return !in_a_program(a, b)              ? BAD_ADDRESS
               : space_keep(&p->space, a, b) ? 0
                                             : NO_ROOM;
    case CALL_DEVICE_OPEN:
        return p->number != 1 ? NOT_ALLOWED : device_open(p, (u32)a);
    case CALL_SIGNAL_CREATE:
        return p->number != 1 ? NOT_ALLOWED : signal_create(p);
    case CALL_SIGNAL:
        o = handle_find(p, (i64)a, INTERRUPT, MAY_SEND, &why);
        if (o) signal_send(o);
        return why;
    }
    o = handle_find(p, (i64)a, DEVICE, MAY_TAKE, &why);
    if (!o) return why;
    if (number == CALL_DEVICE_INTERRUPT) return device_interrupt(p, o);
    if (number == CALL_DEVICE_REGISTERS)
        return b % PAGE || b >= PROGRAM_NET ? BAD_ADDRESS
                                            : device_registers(p, o, b);
    return in_a_program(b, c) ? device_memory(p, o, b, c) : BAD_ADDRESS;
}

static i64 with_child(struct process *p, u64 number, i64 handle, u64 a, u64 b,
                      u64 c) {
    i64 why;
    struct process *child = process_of(p, handle, &why);
    if (!child) return why;
    switch (number) {
    case CALL_PROCESS_START:
        if (child->thread != THREAD_NEW) return WRONG_STATE;
        if (a >= PROGRAM_END || b > PROGRAM_END) return BAD_ADDRESS;
        process_starts(child, a, b, c);
        return 0;
    case CALL_MEMORY_LEND:
        if (child->thread != THREAD_NEW) return WRONG_STATE;
        return in_a_program(a, c) && in_a_program(b, c) &&
                       space_lend_on(&p->space, b, &child->space, a, c)
                   ? 0
                   : BAD_ADDRESS;
    case CALL_PROCESS_STOP: process_end(child, PROCESS_STOPPED, 0); return 0;
    case CALL_REVOKE: return handle_close(child, (i64)a);
    }
    return child->thread == THREAD_ENDED
               ? WRONG_STATE
               : handle_grant(p, child, (i64)a, (u32)b);
}

static i64 bind(struct process *p, i64 handle, i64 receiver) {
    i64 why;
    struct endpoint *e = endpoint_of(p, handle, MAY_MANAGE, &why);
    if (!e) return why;
    struct process *r = receiver ? process_of(p, receiver, &why) : 0;
    if (receiver && !r) return why;
    if (r && r->thread == THREAD_ENDED) return WRONG_STATE;
    endpoint_bind(e, r);
    return 0;
}

/* ---- waiting ---- */
static struct process *ended_child(const struct process *p) {
    for (u32 i = 0; i < PROCESSES; i++) {
        struct process *c = &the_processes[i];
        if (c->in_use && c->creator == p && c->thread == THREAD_ENDED &&
            !c->told)
            return c;
    }
    return 0;
}

int wait_look(struct process *p, u64 now) {
    struct happening h = { 0 };
    struct process *child;
    p->news = 0;
    if ((h.which = (i64)request_ended(p)))
        h.kind = REQUEST_HAS_ENDED;
    else if ((child = ended_child(p)) &&
             (h.which = handle_of(p, &child->object, 0)))
        h.kind = CHILD_HAS_ENDED;
    else if ((h.which = endpoint_has(p)))
        h.kind = ENDPOINT_HAS;
    else if ((h.which = interrupt_has(p)))
        h.kind = INTERRUPT_CAME;
    else if (p->wait_until > now)
        return 0;
    call_answer(&p->registers,
                space_write(&p->space, p->wait_to, &h, sizeof h) ? 0
                                                                 : BAD_ADDRESS);
    return 1;
}

void call_from(struct process *p) {
    struct trap *t = &p->registers;
    u64 number = call_number(t), a = call_value(t, 0), b = call_value(t, 1),
        c = call_value(t, 2), d = call_value(t, 3), now = ticks();
    struct endpoint *e;
    i64 result = NO_SUCH_CALL;
    switch (number) {
    case CALL_END: process_end(p, PROCESS_ENDED, (i64)a); return;
    case CALL_WAIT:
        p->wait_until = clock_ticks(a);
        p->wait_to = b;
        if (!wait_look(p, now)) p->thread = THREAD_WAITS;
        return;
    case CALL_LOG: result = log_line(p, a, b); break;
    case CALL_CLOCK:
        result = (i64)(clock_ns(now) + (a ? clock_day() : 0));
        break;
    case CALL_PROCESS_CREATE: result = create(p, a, b, c); break;
    case CALL_MEMORY_ADD: result = add_memory(p, a); break;
    case CALL_PROCESS_ASK: result = ask(p, (i64)a, b); break;
    case CALL_PROCESS_START:
    case CALL_PROCESS_STOP:
    case CALL_REVOKE:
    case CALL_MEMORY_LEND:
    case CALL_GRANT: result = with_child(p, number, (i64)a, b, c, d); break;
    case CALL_MEMORY_KEEP:
    case CALL_DEVICE_OPEN:
    case CALL_SIGNAL_CREATE:
    case CALL_SIGNAL:
    case CALL_DEVICE_REGISTERS:
    case CALL_DEVICE_INTERRUPT:
    case CALL_DEVICE_MEMORY: result = for_devices(p, number, a, b, c); break;
    case CALL_MEMORY_MORE: result = more_memory(p, a, b); break;
    case CALL_CLOSE: result = handle_close(p, (i64)a); break;
    case CALL_ENDPOINT_CREATE: result = endpoint_create(p); break;
    case CALL_ENDPOINT_BIND: result = bind(p, (i64)a, (i64)b); break;
    case CALL_SEND:
        e = endpoint_of(p, (i64)a, MAY_SEND, &result);
        if (e) result = request_send(p, e, b, c, clock_ticks(d),
                                     call_value(t, 4));
        break;
    case CALL_TAKE:
        e = endpoint_of(p, (i64)a, MAY_TAKE, &result);
        if (e) result = request_take(p, e, b, c, d);
        break;
    case CALL_COLLECT: result = request_collect(p, a, b, c); break;
    case CALL_REPLY: result = request_reply(p, a, b, c); break;
    }
    call_answer(t, result);
}
