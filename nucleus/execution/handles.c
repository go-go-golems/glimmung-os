/* handles.c — the numbers with which a program names things. The place in its
 * table is in the lowest 8 bits, from 1 on. Above them is the number of lives of
 * this place. So an old number does not suddenly mean what is there now. */
#include "../device/device.h"
#include "process.h"

static struct handle *place_of(struct process *p, i64 number) {
    u64 place = ((u64)number & 255) - 1;
    if (number <= 0 || place >= HANDLES_EACH) return 0;
    struct handle *h = &p->handles[place];
    return h->object && h->life == (u64)number >> 8 ? h : 0;
}
static i64 number_of(const struct process *p, const struct handle *h) {
    return (i64)h->life << 8 | (h - p->handles + 1);
}

i64 handle_new(struct process *p, struct object *o, u32 rights) {
    for (u32 i = 0; i < HANDLES_EACH; i++) {
        struct handle *h = &p->handles[i];
        if (h->object) continue;
        h->object = o;
        h->rights = rights;
        h->life++;
        o->handles++;
        return number_of(p, h);
    }
    return NO_ROOM;
}

struct object *handle_find(struct process *p, i64 number, u32 kind, u32 rights,
                           i64 *why) {
    struct handle *h = place_of(p, number);
    *why = !h || h->object->kind != kind       ? NO_SUCH_HANDLE
           : (h->rights & rights) != rights ? NOT_ALLOWED
                                            : 0;
    return *why ? 0 : h->object;
}

i64 handle_of(struct process *p, const struct object *o, u32 rights) {
    for (u32 i = 0; i < HANDLES_EACH; i++)
        if (p->handles[i].object == o &&
            (p->handles[i].rights & rights) == rights)
            return number_of(p, &p->handles[i]);
    return 0;
}

static void close(struct handle *h) {
    struct object *o = h->object;
    h->object = 0;
    if (--o->handles) return;
    if (o->kind == PROCESS)
        process_unused((struct process *)((u8 *)o -
                                          offsetof(struct process, object)));
    else if (o->kind == ENDPOINT)
        endpoint_unused(o);
    else if (o->kind == DEVICE)
        device_unused(o);
}
i64 handle_close(struct process *p, i64 number) {
    struct handle *h = place_of(p, number);
    if (!h) return NO_SUCH_HANDLE;
    close(h);
    return 0;
}
void handles_close(struct process *p) {
    for (u32 i = 0; i < HANDLES_EACH; i++)
        if (p->handles[i].object) close(&p->handles[i]);
}

i64 handle_grant(struct process *p, struct process *to, i64 number,
                 u32 rights) {
    struct handle *h = place_of(p, number);
    if (!h) return NO_SUCH_HANDLE;
    if (!(h->rights & MAY_MANAGE) || !rights || rights & ~h->rights)
        return NOT_ALLOWED;
    return handle_new(to, h->object, rights);
}
