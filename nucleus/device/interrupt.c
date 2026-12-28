/* interrupt.c — see interrupt.h */
#include "interrupt.h"
#include "../../arch/x86_64/alarm.h"

static struct interrupt {
    struct object object;
    u64 came; /* a bit for each process that has not heard of it yet */
} interrupts[DEVICES];
_Static_assert(PROCESSES == 64, "one bit for each");

i64 interrupt_open(struct process *p, u32 i) {
    if (i >= DEVICES) return NO_ROOM;
    interrupts[i].object.kind = INTERRUPT;
    return handle_new(p, &interrupts[i].object, MAY_TAKE | MAY_MANAGE);
}

void interrupt_came(u32 trap) {
    struct interrupt *i = &interrupts[trap - TRAP_DEVICE];
    alarm_taken(); /* the APIC wants to hear it for every kind */
    for (u32 k = 0; k < PROCESSES; k++) {
        struct process *p = &the_processes[k];
        if (!p->in_use || !handle_of(p, &i->object, MAY_TAKE)) continue;
        i->came |= 1ull << k;
        p->news = 1;
    }
}

void interrupt_while_idle(u32 trap) {
    nucleus_lock();
    interrupt_came(trap);
    nucleus_unlock();
}

i64 interrupt_has(struct process *p) {
    u64 bit = 1ull << (p - the_processes);
    for (u32 i = 0; i < DEVICES; i++) {
        i64 h = interrupts[i].came & bit
                    ? handle_of(p, &interrupts[i].object, MAY_TAKE)
                    : 0;
        if (!h) continue;
        interrupts[i].came &= ~bit;
        return h;
    }
    return 0;
}
