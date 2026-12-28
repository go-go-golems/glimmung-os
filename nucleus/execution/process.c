/* process.c — see process.h.
 *
 * The nucleus has one stack for the processor, and none for a program. What a
 * program was doing is in its record. So every way in begins on an empty stack,
 * and every way out is processes_run(). */
#include "process.h"
#include "../../arch/x86_64/alarm.h"
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/paging.h"
#include "../../arch/x86_64/processor.h"
#include "../../abi/ring.h"
#include "../device/interrupt.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/program/bundle.h"
#include "../ipc/endpoint.h"
#include "../memory/frames.h"

enum { TURN_MS = 5 };

struct process the_processes[PROCESSES];
static struct process *current; /* it ran last, and its space is in use */
static const struct boot_info *boot;
static u8 first_fractions[FRACTIONS] __attribute__((aligned(16)));
static u64 since; /* it runs since then, and this is not in its account yet */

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
    since = ticks();
    spaces_start(b->tables);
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
    if (current == p) {
        write_cr3(boot->tables); /* its own are about to go */
        current = 0;
    }
    space_end(&p->space);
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
        if (p->in_use && p->thread == THREAD_READY &&
            (!best || p->account < best->account))
            best = p;
    }
    if (best) last = (u32)(best - the_processes);
    return best;
}

/* An alarm that comes too early does no harm: we look at the time and go on. So
 * one that is set for an earlier time can stay. This matters, because each change
 * takes a microsecond or more in a simulator. */
static void alarm_before(u64 time, u64 now) {
    static u64 set = FOR_EVER;
    if (set > now && set <= time) return;
    alarm_at(set = time);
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

_Noreturn void processes_run(void) {
    static int quiet;
    for (;;) {
        u64 now = ticks(), next = look_at_waiting(now);
        struct process *p = choose();
        if (p) {
            if (p != current) {
                event_by(p->number, EVENT_RUN, 0, 0);
                if (current) fractions_save(current->fractions);
                fractions_load(p->fractions);
                write_cr3(p->space.tables);
                current = p;
            }
            traps_save_to(&p->registers);
            alarm_before(MIN(next, now + TURN_MS * boot->ticks_per_ms), now);
            since = now;
            program_goes_on(&p->registers);
        }
        if (next == FOR_EVER && !quiet) {
            quiet = 1;
            event(EVENT_END, 0, 0);
            log("nucleus: end of run, %llu frames are free\n", the_frames.free);
        }
        alarm_before(next, now);
        sleep_until_interrupt();
    }
}

/* A program was interrupted. */
_Noreturn void program_stopped(struct trap *t) {
    struct process *p = current;
    /* Traps with a stack of their own are not about the program. */
    if (!p || t != &p->registers) {
        trap(t);
        stop_here();
    }
    u64 now = ticks();
    p->used += now - since;
    p->account += now - since;
    since = now;
    requests_look(now); /* a time that is over comes before what is asked */
    if (t->vector == TRAP_CALL)
        call_from(p);
    else if (t->vector == TRAP_ALARM)
        alarm_taken();
    else if (t->vector - TRAP_DEVICE < DEVICES)
        interrupt_came((u32)t->vector);
    else if (t->vector != TRAP_SPURIOUS) {
        p->report.trap = t->vector;
        p->report.at = t->rip;
        p->report.address = t->vector == TRAP_PAGE_FAULT ? read_cr2() : 0;
        event_by(p->number, EVENT_TRAP, t->rip, t->vector);
        process_end(p, PROCESS_FAILED, 0);
    }
    processes_run();
}
