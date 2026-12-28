/* faults.c — see faults.h */
#include "faults.h"
#include "../arch/x86_64/cpu.h"
#include "../boot/bootinfo.h"
#include "log.h"

static const char *const names[] = {
    [0] = "division error",
    [1] = "debug exception",
    [2] = "non-maskable interrupt",
    [3] = "breakpoint",
    [4] = "overflow",
    [5] = "bound exceeded",
    [6] = "invalid instruction",
    [7] = "no floating-point unit",
    [8] = "double fault",
    [10] = "invalid task state segment",
    [11] = "segment not present",
    [12] = "stack segment fault",
    [13] = "general protection fault",
    [14] = "page fault",
    [16] = "floating-point error",
    [17] = "alignment check",
    [18] = "machine check",
    [19] = "SIMD floating-point error",
    [20] = "virtualization exception",
    [21] = "control protection exception",
};

static const char *name_of(u64 vector) {
    if (vector < COUNT(names) && names[vector]) return names[vector];
    return vector < 32 ? "unknown exception" : "interrupt nobody asked for";
}

/* Every function begins by saving the register RBP and then points it at the
 * place where it was saved. So the saved values form a chain through the
 * callers, and beside each lies the address to return to. */
static void log_callers(const struct trap *t) {
    const u64 bottom = STACK_TOP - STACK_PAGES * PAGE;
    log("nucleus: called from");
    /* A function that failed at its first instruction has not saved RBP yet.
     * The address to return to is still the last thing on the stack. */
    if (t->vector == TRAP_PAGE_FAULT && t->error & PAGE_RUN &&
        t->rsp >= bottom && t->rsp < STACK_TOP)
        log(" %llx", *(const u64 *)t->rsp);
    u64 rbp = t->rbp;
    /* a damaged chain must not lead us out of the stack */
    for (int n = 0; n < 8 && rbp % 8 == 0 && rbp >= bottom &&
                    rbp <= STACK_TOP - 16; n++) {
        const u64 *saved = (const u64 *)rbp;
        log(" %llx", saved[1]);
        if (saved[0] <= rbp) break;
        rbp = saved[0];
    }
    log("\n");
}

static void log_trap(const struct trap *t) {
    log("nucleus: %s at %llx", name_of(t->vector), t->rip);
    if (t->vector == TRAP_PAGE_FAULT)
        log(": %s %llx, %s",
            t->error & PAGE_RUN     ? "running"
            : t->error & PAGE_WRITE ? "writing to"
                                    : "reading",
            read_cr2(),
            t->error & PAGE_WAS_PRESENT ? "which this page does not allow"
                                        : "where nothing is mapped");
    else if (t->vector == TRAP_DOUBLE_FAULT &&
             read_cr2() / PAGE == STACK_TOP / PAGE - STACK_PAGES - 1)
        log(": the stack is full");
    else if (t->error)
        log(", error code %llx", t->error);
    log("\n");
    log("nucleus: rax %016llx rbx %016llx rcx %016llx rdx %016llx\n", t->rax,
        t->rbx, t->rcx, t->rdx);
    log("nucleus: rsi %016llx rdi %016llx rbp %016llx rsp %016llx\n", t->rsi,
        t->rdi, t->rbp, t->rsp);
    log("nucleus: r8  %016llx r9  %016llx r10 %016llx r11 %016llx\n", t->r8,
        t->r9, t->r10, t->r11);
    log("nucleus: r12 %016llx r13 %016llx r14 %016llx r15 %016llx\n", t->r12,
        t->r13, t->r14, t->r15);
    log_callers(t);
}

void trap(struct trap *t) {
    static int reporting;
    if (t->vector == TRAP_BREAKPOINT) {
        log("nucleus: breakpoint before %llx\n", t->rip);
        return;
    }
    /* a mistake in this file would lead here again, without end */
    if (reporting++) {
        log("nucleus: %s at %llx while reporting the one before\n",
            name_of(t->vector), t->rip);
        stop_here();
    }
    log_trap(t);
    log("nucleus: end of run\n");
    stop_here();
}
