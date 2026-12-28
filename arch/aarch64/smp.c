/* One image and one allocator. CPU 1 only exercises the interrupt path.
 * It never reinitializes the nucleus, the shared tables or the console. */
#include "arm.h"
#include "irq.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"

extern u8 secondary_entry[];

static int cpu_on(void) {
    /* PSCI 64-bit CPU_ON via the HVC conduit required by read_virt. */
    register u64 fn __asm__("x0") = 0xc4000003;
    register u64 target __asm__("x1") = board.mpidr[1];
    register u64 pc __asm__("x2") = LOAD + ((u64)secondary_entry - IMAGE_BASE);
    register u64 context __asm__("x3") = 1;
    __asm__ volatile("dsb sy; hvc #0"
        : "+r"(fn), "+r"(target), "+r"(pc), "+r"(context)
        :: "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12",
           "x13", "x14", "x15", "x16", "x17", "cc", "memory");
    return (int)fn;
}

enum { STARTING, READY, DONE, HELD, INIT_FAILED, NO_PENDING, NO_HANDLER };
static u32 phase;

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

_Noreturn void secondary_main(void) {
    if (affinity() != board.mpidr[1] || !gic_start(1)) finish(INIT_FAILED);
    publish(READY);
    u64 limit = ticks() + 2 * counter_hz();
    while (!signal_pending())
        if (ticks() >= limit) finish(NO_PENDING);
    if (received(1)) finish(NO_PENDING);
    if (same_text(board.trial, "masked")) finish(HELD);

    irq_on();
    while (!received(1))
        if (ticks() >= limit) finish(NO_HANDLER);
    irq_off();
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
            irq_off();
            log("smp: phase=%u expected=%u\n", observed, goal);
            refuse("secondary startup or interrupt failed");
        }
    }
}

static void launch(void) {
    if (board.cpus != 2 || (board.mpidr[0] & 255) >= 16 ||
        (board.mpidr[1] & 255) >= 16) refuse("need two SGI targets");
    if (!gic_start(0)) refuse("GIC startup");
    int result = cpu_on();
    log("smp: PSCI CPU_ON target=0x%llx status=%d\n", board.mpidr[1], result);
    if (result) refuse("CPU_ON failed");
    await_phase(READY);
    irq_on();
    signal_cpu(1);
}

void trial_smp(void) {
    launch();
    await_phase(DONE);
    irq_off();
    if (received(0) != 1 || received(1) != 1) refuse("duplicate SGI");
    log("smp: SGI %u pending while masked on CPU 1\n", MAIL);
    log("smp: CPU 0 -> 1 -> 0, both handlers returned\n");
}

void trial_masked(void) {
    launch();
    await_phase(HELD);  /* CPU 1 saw a pending SGI and kept DAIF.I set. */
    u64 until = ticks() + counter_hz() / 100;
    while (ticks() < until) {}
    irq_off();
    if (received(0) || received(1)) refuse("unexpected delivery");
    log("masked: SGI %u pending on CPU 1, no reply in 10 ms\n", MAIL);
}
