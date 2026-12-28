/* process.c — see process.h.
 *
 * The nucleus has one stack for the processor, and none for a program. What a
 * program was doing is in its record. So every way in begins on an empty stack,
 * and every way out is processes_run(). */
#include "process.h"
#include "../../arch/x86_64/alarm.h"
#include "../../arch/x86_64/apic.h"
#include "../../arch/x86_64/launch.h"
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/paging.h"
#include "../../arch/x86_64/processor.h"
#include "../../abi/ring.h"
#include "../device/device.h"
#include "../device/interrupt.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/stop.h"
#include "../../lib/program/bundle.h"
#include "../ipc/endpoint.h"
#include "../memory/frames.h"

enum { TURN_MS = 5 };

struct process the_processes[PROCESSES];
/* what there is once for each processor */
static struct processor_local {
    struct process *current; /* it ran last here, and its space is in use */
    u64 since;  /* it runs since then, and this is not in its account yet */
    u64 alarm;  /* the time that it is set for */
    int sleeps;
    u8 stack[16384] __attribute__((aligned(16)));
} locals[PROCESSORS];
static u32 processor_count = 1;
static u8 index_of[256]; /* by the number of the APIC */

static u32 here(void) {
    u32 number;
    ticks_and_processor(&number);
    return index_of[number & 255];
}

static u32 lock_next, lock_now; /* tickets: whoever comes first is first */
void nucleus_lock(void) {
    u32 mine = __atomic_fetch_add(&lock_next, 1, __ATOMIC_RELAXED);
    while (__atomic_load_n(&lock_now, __ATOMIC_ACQUIRE) != mine) relax();
}
void nucleus_unlock(void) {
    __atomic_store_n(&lock_now, lock_now + 1, __ATOMIC_RELEASE);
}
static const struct boot_info *boot;
static u8 first_fractions[FRACTIONS] __attribute__((aligned(16)));

u64 ticks_ns(u64 ticks) {
    u64 each = boot->ticks_per_ms;
    return ticks / each * 1000000 + ticks % each * 1000000 / each;
}
u64 clock_ns(u64 ticks) { return ticks_ns(ticks - boot->loader_started); }
u64 clock_day(void) { return boot->clock * 1000000000; }
u64 clock_ticks(u64 ns) {
    u64 each = boot->ticks_per_ms;
    if (ns / 1000000 > (1ull << 62) / each) return FOR_EVER;
    return boot->loader_started + ns / 1000000 * each +
           ns % 1000000 * each / 1000000;
}

/* ---- beginning ---- */
struct process *process_new(struct process *creator, const char *name,
                            u32 most) {
    static u32 numbers;
    for (u32 i = 0; i < PROCESSES; i++) {
        struct process *p = &the_processes[i];
        if (p->in_use) continue;
        *p = (struct process){ .in_use = 1, .object.kind = PROCESS,
                               .creator = creator, .number = ++numbers };
        memcpy(p->name, name, sizeof p->name - 1);
        p->report.number = p->number;
        if (!space_start(&p->space, most)) {
            space_end(&p->space);
            p->in_use = 0;
            return 0;
        }
        event_by(p->number, EVENT_BEGIN, creator ? creator->number : 0, most);
        return p;
    }
    return 0;
}

/* the smallest account of those that are ready, but for this one */
static u64 lowest(const struct process *but) {
    u64 low = FOR_EVER;
    for (u32 i = 0; i < PROCESSES; i++) {
        const struct process *p = &the_processes[i];
        if (p != but && p->in_use && p->thread == THREAD_READY)
            low = MIN(low, p->account);
    }
    return low;
}

void process_starts(struct process *p, u64 entry, u64 stack, u64 argument) {
    enum { INTERRUPTS_ON = 1 << 9, ALWAYS_1 = 1 << 1 };
    p->registers = (struct trap){
        .rip = entry, .cs = PROGRAM_CODE, .flags = INTERRUPTS_ON | ALWAYS_1,
        .rsp = stack, .ss = PROGRAM_DATA, .rdi = argument,
    };
    memcpy(p->fractions, first_fractions, FRACTIONS);
    u64 low = lowest(p);
    p->account = low == FOR_EVER ? 0 : low;
    p->thread = THREAD_READY;
    p->report.state = PROCESS_RUNS;
}

static void wake(struct process *p) {
    /* Sleep is not saved up: it is one turn in front of the others at most. */
    u64 low = lowest(p), turn = TURN_MS * boot->ticks_per_ms;
    if (low != FOR_EVER && low > turn && p->account < low - turn)
        p->account = low - turn;
    p->thread = THREAD_READY;
}

/* the nucleus does this for one program only */
static const char *load(struct process *p, const void *file, u64 bytes) {
    u64 entry;
    const char *wrong = program_check(
        file, bytes, PROGRAM_NET, &entry);
    if (wrong) return wrong;
    struct program_part part;
    for (int i = 0; program_part(file, i, &part); i++)
        for (u64 at = 0; at < part.in_memory; at += PAGE) {
            u8 *page = space_add(&p->space, part.address + at,
                                 (part.may_write ? MAP_WRITE : 0) |
                                     (part.may_run ? 0 : MAP_NO_RUN));
            if (!page) return "there is too little memory for it";
            if (at < part.in_file)
                memcpy(page, part.from + at, MIN(PAGE, part.in_file - at));
        }
    for (u32 i = 1; i <= PROGRAM_STACK_PAGES; i++)
        if (!space_add(&p->space, PROGRAM_STACK_TOP - i * PAGE,
                       MAP_WRITE | MAP_NO_RUN))
            return "there is too little memory for its stack";
    if (!space_lend(&p->space, PROGRAM_BUNDLE, boot->bundle,
                    boot->bundle_bytes, 0) ||
        !space_lend(&p->space, PROGRAM_SETTINGS, boot->settings, PAGE, 0))
        return "there is too little memory to show it the bundle";
    if (boot->net && (interrupt_open(p, 0) != PROGRAM_NET_INTERRUPT ||
                      !space_lend(&p->space, PROGRAM_NET, boot->net,
                                  sizeof(struct net_ring), MAP_WRITE)))
        return "it cannot get the network card";
    /* as after a call: a function expects a multiple of 16, less 8 */
    process_starts(p, entry, PROGRAM_STACK_TOP - 8, boot->bundle_bytes);
    return 0;
}

const char *process_first(const struct boot_info *b) {
    const void *file = (const void *)(DIRECT + b->bundle);
    const struct bundle_entry *e = bundle_at(file, b->bundle_bytes, 0);
    boot = b;
    spaces_start(b->tables);
    devices_start(b);
    processor_with_fractions();
    fractions_save(first_fractions);
    if (!alarm_start()) return "this processor has no alarm that we know";
    if (!e) return "the bundle of programs is damaged";
    struct process *p = process_new(0, e->name, 1u << 20);
    if (!p) return "there is no memory for it";
    const char *wrong = load(p, (const u8 *)file + e->offset, e->bytes);
    if (wrong) process_end(p, PROCESS_FAILED, 0);
    return wrong;
}

/* ---- ending ---- */
void process_unused(struct process *p) {
    if (p->thread == THREAD_NEW) process_end(p, PROCESS_STOPPED, 0);
    if (p->thread == THREAD_ENDED) p->in_use = 0;
}

void process_end(struct process *p, u32 how, i64 result) {
    if (p->thread == THREAD_ENDED) return;
    if (p->on && p->on != here() + 1) {
        if (!p->leave) send_interrupt(boot->processors[p->on - 1], TRAP_LOOK);
        p->leave = how;
        return;
    }
    p->thread = THREAD_ENDED;
    p->report.state = how;
    p->report.result = result;
    p->report.nanoseconds = ticks_ns(p->used);
    requests_forget(p);
    for (u32 i = 0; i < PROCESSES; i++) {
        struct process *child = &the_processes[i];
        if (!child->in_use || child->creator != p) continue;
        process_end(child, PROCESS_STOPPED, 0);
        child->creator = 0;
    }
    handles_close(p);
    if (locals[here()].current == p) {
        write_cr3(boot->tables); /* its own are about to go */
        locals[here()].current = 0;
    }
    if (devices_release(p))
        space_end(&p->space);
    else
        p->space = (struct space){ 0 }; /* its pages are lost */
    event_by(p->number, EVENT_OVER, how, (u64)result);
    if (how == PROCESS_FAILED)
        log("nucleus: program %u, %s, has failed: trap %llu at %llx, address "
            "%llx\n", p->number, p->name, p->report.trap, p->report.at,
            p->report.address);
    if (p->creator) p->creator->news = 1;
    if (!p->object.handles) p->in_use = 0;
}

/* ---- who is next ---- */
static struct process *choose(void) {
    static u32 last;
    struct process *best = 0;
    for (u32 i = 1; i <= PROCESSES; i++) {
        struct process *p = &the_processes[(last + i) % PROCESSES];
        if (p->in_use && p->thread == THREAD_READY && !p->on &&
            (!best || p->account < best->account))
            best = p;
    }
    if (best) last = (u32)(best - the_processes);
    return best;
}

/* An alarm that comes too early does no harm: we look at the time and go on. So
 * one that is set for an earlier time can stay. This matters, because each change
 * takes a microsecond or more in a simulator. */
static void alarm_before(struct processor_local *l, u64 time, u64 now) {
    if (l->alarm > now && l->alarm <= time) return;
    alarm_at(l->alarm = time);
}

/* Wakes whoever has waited for something that is there now. The time at which
 * the next one wants to be woken. */
static u64 look_at_waiting(u64 now) {
    u64 next = requests_look(now);
    for (u32 i = 0; i < PROCESSES; i++) {
        struct process *p = &the_processes[i];
        if (!p->in_use || p->thread != THREAD_WAITS) continue;
        if (p->news || p->wait_until <= now) wait_look(p, now);
        if (p->registers.rax != CALL_WAIT)
            wake(p);
        else
            next = MIN(next, p->wait_until);
    }
    return next;
}

/* The program that ran here gives the processor away. Its fractions are still in
 * the registers, and another processor may run it next. */
static void put_aside(struct processor_local *l) {
    if (!l->current) return;
    fractions_save(l->current->fractions);
    l->current = 0;
}

/* Somebody else could run, too. If a processor sleeps, it gets a sign. */
static void share_work(void) {
    int more = 0;
    for (u32 i = 0; i < PROCESSES && !more; i++)
        more = the_processes[i].in_use && !the_processes[i].on &&
               the_processes[i].thread == THREAD_READY;
    for (u32 i = 0; more && i < processor_count; i++)
        if (locals[i].sleeps) {
            locals[i].sleeps = 0;
            send_interrupt(boot->processors[i], TRAP_LOOK);
            return;
        }
}

static int all_quiet(void) {
    for (u32 i = 0; i < PROCESSES; i++)
        if (the_processes[i].in_use && the_processes[i].on) return 0;
    return 1;
}

_Noreturn void processes_run(void) {
    static int quiet;
    u32 me = here();
    struct processor_local *l = &locals[me];
    for (;;) {
        u64 now = ticks(), next = look_at_waiting(now);
        if (!me) devices_look();
        struct process *p = choose();
        if (p) {
            if (p != l->current) {
                put_aside(l);
                event_by(p->number, EVENT_RUN, 0, 0);
                fractions_load(p->fractions);
                write_cr3(p->space.tables);
                l->current = p;
            }
            p->on = me + 1;
            traps_save_to(me, &p->registers,
                          me ? (u64)(l->stack + sizeof l->stack) : STACK_TOP);
            alarm_before(l, MIN(next, now + TURN_MS * boot->ticks_per_ms), now);
            l->since = now;
            share_work();
            nucleus_unlock();
            program_goes_on(&p->registers);
        }
        /* The tables of a program may go while we sleep. */
        put_aside(l);
        write_cr3(boot->tables);
        if (next == FOR_EVER && !quiet && all_quiet()) {
            quiet = 1;
            event(EVENT_END, 0, 0);
            log("nucleus: end of run, %llu frames are free\n", the_frames.free);
        }
        alarm_before(l, next, now);
        l->sleeps = 1;
        nucleus_unlock();
        sleep_until_interrupt();
        nucleus_lock();
        l->sleeps = 0;
    }
}

/* A program was interrupted. */
_Noreturn void program_stopped(struct trap *t) {
    nucleus_lock();
    struct processor_local *l = &locals[here()];
    struct process *p = l->current;
    /* Traps with a stack of their own are not about the program. */
    if (!p || t != &p->registers) {
        trap(t);
        stop_here();
    }
    u64 now = ticks();
    p->on = 0;
    p->used += now - l->since;
    p->account += now - l->since;
    requests_look(now); /* a time that is over comes before what is asked */
    if (t->vector - TRAP_DEVICE < DEVICES)
        interrupt_came((u32)t->vector);
    else if (t->vector == TRAP_ALARM || t->vector == TRAP_LOOK)
        alarm_taken();
    if (p->leave)
        process_end(p, p->leave, 0);
    else if (t->vector == TRAP_CALL)
        call_from(p);
    else if (t->vector < TRAP_ALARM) {
        p->report.trap = t->vector;
        p->report.at = t->rip;
        p->report.address = t->vector == TRAP_PAGE_FAULT ? read_cr2() : 0;
        event_by(p->number, EVENT_TRAP, t->rip, t->vector);
        process_end(p, PROCESS_FAILED, 0);
    }
    processes_run();
}

/* ---- the other processors ---- */
static _Noreturn void processor_main(u64 me) {
    processor_start(boot->tables, (u32)me);
    processor_with_fractions();
    alarm_start();
    locals[me].alarm = FOR_EVER;
    stop_ready(boot);
    nucleus_lock();
    processes_run();
}

void processors_start(const struct boot_info *b) {
    const struct used_range *code = used_for(b, USE_START_CODE);
    boot = b;
    locals[0].alarm = FOR_EVER;
    index_of[b->processors[0] & 255] = 0;
    for (u32 i = 1; code && i < b->processor_count && i < PROCESSORS; i++) {
        index_of[b->processors[i] & 255] = (u8)i;
        const struct launch l = {
            .tables = b->firmware_tables,
            .stack = (u64)(locals[i].stack + sizeof locals[i].stack),
            .entry = (u64)processor_main,
            .argument = i,
        };
        if (!processor_launch(b->processors[i], code->start, &l,
                              b->ticks_per_ms))
            log("nucleus: processor %u does not answer\n", b->processors[i]);
        else
            processor_count = i + 1;
    }
    log("nucleus: %u processors run programs\n", processor_count);
}
