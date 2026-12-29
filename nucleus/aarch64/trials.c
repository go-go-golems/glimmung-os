/* trials.c — the trials for AArch64. tools/aarch64/run.py starts them and compares
 * what they say with the memory of the stopped machine. */
#include "trials.h"
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/gic.h"
#include "../../arch/aarch64/alarm.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"
#include "../memory/frames.h"

/* waits for something that never comes, and hears no ordinary interrupt */
static void trial_hang(const struct boot_info *boot) {
    interrupts_off();
    log("trial hang: interrupts masked\n");
    if (board.ram) wait_here(); /* the labs look for this function */
    static volatile u32 answer;
    while (!answer) {} /* planted: hang */
}
/* the same, and it does not even hear the signal of arch/hold.h */
static void trial_deaf(const struct boot_info *boot) {
    __asm__ volatile("msr daifset, #15" ::: "memory");
    log("trial deaf: no signal arrives here\n");
    for (;;) relax(); /* planted: deaf */
}

static void trial_breakpoint(const struct boot_info *boot) {
    if (check_brk() != 0x1357) refuse("breakpoint lost register state");
    log("trial breakpoint: and on it goes, ESR was %llx\n", last_trap[0].esr);
}

/* the memory of another kernel, if there is one */
static void trial_neighbour(const struct boot_info *boot) {
    const struct used_range *other = used_for(boot, USE_KEPT_BACK);
    u64 at = other ? other->start : board.kept; /* the second one: in the labs */
    if (!at) {
        log("trial neighbour: no memory is kept back from us\n");
        return;
    }
    write_word(DIRECT + at);
}

static void trial_double(const struct boot_info *boot) {
    struct frames *f = &the_frames;
    u64 before = f->free, p = frame_take(f);
    if (!p || !frame_give(f, p) || frame_give(f, p) || f->free != before)
        refuse("bad frame return");
    log("trial double: rejected a second return of 0x%llx\n", p);
}

/* ---- the alarm ---- */
static u32 delivered;
static u64 fired[2];
static void count_alarm(const struct trap *t, u32 id) {
    u32 n = __atomic_load_n(&delivered, __ATOMIC_RELAXED);
    if (id == board.ppi && n < COUNT(fired)) fired[n] = ticks();
    event(EVENT_TRAP, t->pc, id == board.ppi ? TRAP_ALARM : TRAP_UNKNOWN);
    __atomic_store_n(&delivered, n + 1, __ATOMIC_RELEASE);
}
static u32 count(void) {
    return __atomic_load_n(&delivered, __ATOMIC_ACQUIRE);
}

static void trial_timer(const struct boot_info *boot) {
    if (!alarm_start()) refuse("GIC startup");
    interrupt_watcher = count_alarm;
    u64 hz = counter_hz(), delay = hz / 500;
    log("gic: distributor=0x%llx redistributors=0x%llx PPI=%u Hz=%llu\n",
        board.gicd, board.gicr, board.ppi, hz);
    for (u32 i = 0; i < 2; i++) {
        u64 deadline = ticks() + delay, until = deadline + hz;
        alarm_at(deadline);
        if (!i) {
            /* Its time comes while the processor hears no interrupts. */
            for (u64 state = 0; !(state & 4);) {
                __asm__ volatile("mrs %0, cntv_ctl_el0" : "=r"(state));
                if (ticks() >= until) refuse("timer did not assert");
            }
            if (count()) refuse("IRQ while masked");
            log("timer: pending while masked, count=0\n");
        }
        interrupts_on();
        while (count() == i)
            if (ticks() >= until) refuse("missing timer IRQ");
        wait_ticks(delay); /* and it does not come again */
        interrupts_off();
        if (count() != i + 1 || fired[i] < deadline)
            refuse("early or repeated timer IRQ");
        log("timer: IRQ %u deadline=%llu fired=%llu returned\n", i + 1,
            deadline, fired[i]);
    }
    interrupt_watcher = 0;
}

/* An alarm rings while the processor hears no interrupts, and before it does, the
 * next one is set. The interrupt of the first can still come, and the second one has
 * to come in any case (gic_take). */
static void trial_late(const struct boot_info *boot) {
    if (!alarm_start()) refuse("GIC startup");
    interrupt_watcher = count_alarm;
    u64 part = counter_hz() / 500;
    alarm_at(ticks() + part);
    wait_ticks(2 * part);
    u64 second = ticks() + part, end = second + 20 * part;
    alarm_at(second);
    interrupts_on();
    u32 n;
    do n = MIN(count(), (u32)COUNT(fired));
    while (!(n && fired[n - 1] >= second) && ticks() < end);
    interrupts_off();
    interrupt_watcher = 0;
    if (!n || fired[n - 1] < second) refuse("the second alarm never came");
    log("trial late: the second alarm came, after %u late interrupts\n", n - 1);
}

const struct trial trials_that_fail[] = {
    { "hang", trial_hang },           { "breakpoint", trial_breakpoint },
    { "masked", trial_masked },       { "timer", trial_timer },
    { "smp", trial_smp },             { "double", trial_double },
    { "null", trial_null },           { "constant", trial_constant },
    { "stack", trial_stack },         { "data", trial_data },
    { "undefined", trial_undefined }, { "otherbrk", trial_otherbrk },
    { "neighbour", trial_neighbour }, { "late", trial_late },
    { "deaf", trial_deaf },
    { 0, 0 },
};
