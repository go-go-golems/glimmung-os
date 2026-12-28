/* interrupt.c — see interrupt.h */
#include "interrupt.h"
#include "../../arch/x86_64/alarm.h"

static struct interrupt {
    struct object object;
    u64 came; /* a bit for each process that has not heard of it yet */
} interrupts[DEVICES + 16]; /* the last ones are signals */
_Static_assert(PROCESSES == 64, "one bit for each");

i64 interrupt_open(struct process *p, u32 i) {
    if (i >= DEVICES) return NO_ROOM;
    interrupts[i].object.kind = INTERRUPT;
    return handle_new(p, &interrupts[i].object, MAY_TAKE | MAY_MANAGE);
}

static void tell(struct interrupt *i) {
    for (u32 k = 0; k < PROCESSES; k++) {
        struct process *p = &the_processes[k];
        if (!p->in_use || !handle_of(p, &i->object, MAY_TAKE)) continue;
        i->came |= 1ull << k;
        p->news = 1;
    }
}
void interrupt_came(u32 trap) {
    alarm_taken(); /* the APIC wants to hear it for every kind */
    tell(&interrupts[trap - TRAP_DEVICE]);
}

i64 signal_create(struct process *p) {
    for (u32 i = DEVICES; i < COUNT(interrupts); i++) {
        if (interrupts[i].object.kind) continue;
        interrupts[i].came = 0;
        interrupts[i].object.kind = INTERRUPT;
        return handle_new(p, &interrupts[i].object,
                          MAY_SEND | MAY_TAKE | MAY_MANAGE);
    }
    return NO_ROOM;
}
void signal_send(struct object *o) { tell((struct interrupt *)o); }

void interrupt_while_idle(u32 trap) {
    nucleus_lock();
    interrupt_came(trap);
    nucleus_unlock();
}

i64 interrupt_has(struct process *p) {
    u64 bit = 1ull << (p - the_processes);
    for (u32 i = 0; i < COUNT(interrupts); i++) {
        i64 h = interrupts[i].came & bit
                    ? handle_of(p, &interrupts[i].object, MAY_TAKE)
                    : 0;
        if (!h) continue;
        interrupts[i].came &= ~bit;
        return h;
    }
    return 0;
}
