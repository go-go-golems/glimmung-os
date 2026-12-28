/* interrupt.c — see interrupt.h */
#include "interrupt.h"
#include "../../arch/x86_64/alarm.h"

static struct interrupt {
    struct object object;
    int came;
} interrupts[DEVICES];

i64 interrupt_open(struct process *p, u32 i) {
    if (i >= DEVICES) return NO_ROOM;
    interrupts[i].object.kind = INTERRUPT;
    return handle_new(p, &interrupts[i].object, MAY_TAKE | MAY_MANAGE);
}

void interrupt_came(u32 trap) {
    struct interrupt *i = &interrupts[trap - TRAP_DEVICE];
    alarm_taken(); /* the APIC wants to hear it for every kind */
    i->came = 1;
    for (u32 k = 0; k < PROCESSES; k++)
        if (the_processes[k].in_use &&
            handle_of(&the_processes[k], &i->object, MAY_TAKE))
            the_processes[k].news = 1;
}

i64 interrupt_has(struct process *p) {
    for (u32 i = 0; i < DEVICES; i++) {
        i64 h = interrupts[i].came
                    ? handle_of(p, &interrupts[i].object, MAY_TAKE)
                    : 0;
        if (!h) continue;
        interrupts[i].came = 0;
        return h;
    }
    return 0;
}
