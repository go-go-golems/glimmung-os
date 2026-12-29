/* One image and one allocator. CPU 1 only exercises the interrupt path.
 * It never reinitializes the nucleus, the shared tables or the console. */
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/gic.h"
#include "../../arch/aarch64/processor.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"
#include "trials.h"

enum { STARTING, READY, DONE, HELD, INIT_FAILED, NO_PENDING, NO_HANDLER };
static u32 phase;
static const struct boot_info *the_boot;

static u32 messages[2];
static u32 received(u32 slot) {
    return __atomic_load_n(&messages[slot], __ATOMIC_ACQUIRE);
}
static void count_message(const struct trap *t, u32 id) {
    event(EVENT_TRAP, t->pc, id == MAIL ? TRAP_LOOK : TRAP_UNKNOWN);
    __atomic_fetch_add(&messages[t->cpu], 1, __ATOMIC_RELEASE);
}

static void publish(u32 value) {
    __atomic_store_n(&phase, value, __ATOMIC_RELEASE);
}

static u32 state(void) {
    return __atomic_load_n(&phase, __ATOMIC_ACQUIRE);
}

static _Noreturn void finish(u32 result) {
    publish(result);
    wait_here();
}

static void secondary_main(u64 slot) {
    processor_start(the_boot->tables, (u32)slot);
    if (affinity() != board.mpidr[1] || !gic_start(1)) finish(INIT_FAILED);
    publish(READY);
    u64 limit = ticks() + 2 * counter_hz();
    while (!signal_pending())
        if (ticks() >= limit) finish(NO_PENDING);
    if (received(1)) finish(NO_PENDING);
    if (same_text(board.trial, "masked")) finish(HELD);

    interrupts_on();
    while (!received(1))
        if (ticks() >= limit) finish(NO_HANDLER);
    interrupts_off();
    /* This line is reachable only after returning from the interrupt. */
    signal_cpu(0);
    finish(DONE);
}

static void await_phase(u32 goal) {
    u64 limit = ticks() + 3 * counter_hz();
    for (;;) {
        u32 observed = state();
        if (observed == goal && (goal != DONE || received(0))) return;
        if ((observed > READY && observed != goal) || ticks() >= limit) {
            interrupts_off();
            log("smp: phase=%u expected=%u\n", observed, goal);
            refuse("secondary startup or interrupt failed");
        }
    }
}

static void launch(void) {
    /* the second stack is in the tables of boot/virt only */
    if (!board.ram || board.cpus != 2 || (board.mpidr[0] & 255) >= 16 ||
        (board.mpidr[1] & 255) >= 16) refuse("need two SGI targets");
    if (!gic_start(0)) refuse("GIC startup");
    interrupt_watcher = count_message;
    /* below the first stack and its guard, there is a second one */
    int begun = processor_begin(the_boot, 1, STACK_TOP - (STACK_PAGES + 1) * PAGE,
                                secondary_main);
    log("smp: processor 1 at 0x%llx %s\n", board.mpidr[1],
        begun ? "has begun" : "does not answer");
    if (!begun) refuse("CPU_ON failed");
    await_phase(READY);
    interrupts_on();
    signal_cpu(1);
}

void trial_smp(const struct boot_info *boot) {
    the_boot = boot;
    launch();
    await_phase(DONE);
    interrupts_off();
    if (received(0) != 1 || received(1) != 1) refuse("duplicate SGI");
    log("smp: SGI %u pending while masked on CPU 1\n", MAIL);
    log("smp: CPU 0 -> 1 -> 0, both handlers returned\n");
}

void trial_masked(const struct boot_info *boot) {
    the_boot = boot;
    launch();
    await_phase(HELD);  /* CPU 1 saw a pending SGI and kept DAIF.I set. */
    u64 until = ticks() + counter_hz() / 100;
    while (ticks() < until) {}
    interrupts_off();
    if (received(0) || received(1)) refuse("unexpected delivery");
    log("masked: SGI %u pending on CPU 1, no reply in 10 ms\n", MAIL);
}
