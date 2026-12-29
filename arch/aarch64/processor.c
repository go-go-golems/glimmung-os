/* processor.c — see processor.h. Each register is written as a whole, as in the
 * other folder. */
#include "processor.h"
#include "../../boot/bootinfo.h"
#include "board.h"
#include "cpu.h"
#include "hold.h"
#include "psci.h"
#include "../../lib/kernel/stop.h"
#include "traps.h"

#define READ(reg, v) __asm__ volatile("mrs %0, " #reg : "=r"(v))
#define WRITE(reg, v) \
    __asm__ volatile("msr " #reg ", %0; isb" ::"r"((u64)(v)) : "memory")

u32 this_processor(void) {
    u64 id = affinity();
    for (u32 i = 1; i < board.cpus; i++)
        if (board.mpidr[i] == id) return i;
    return 0;
}

/* The translation control register, TCR_EL1. For each of the two roots: how many
 * bits of an address have to be equal (16), that the tables are read through the
 * caches, and pages of 4096 bytes. */
enum { NO_LOW_ADDRESSES = 1 << 7 };
#define TRANSLATION (16 | 1 << 8 | 1 << 10 | 3 << 12 | 16 << 16 | 1 << 24 | \
                     1 << 26 | 3 << 28 | 2ull << 30)

u64 translation_control(void) {
    u64 sizes, most = 5; /* 48 bits: more need other page tables */
    READ(id_aa64mmfr0_el1, sizes);
    return TRANSLATION | MIN(sizes & 15, most) << 32;
}

void processor_start(u64 tables, u32 i) {
    (void)i;
    WRITE(sctlr_el1, SYSTEM_CONTROL);
    WRITE(ttbr1_el1, tables);
    WRITE(tcr_el1, translation_control() | NO_LOW_ADDRESSES);
    WRITE(cpacr_el1, 0); /* whoever uses fractions gets a trap */
    WRITE(cntkctl_el1, 2); /* programs may read the counter, not set the alarm */
    WRITE(mdscr_el1, 0);
    tables_use(tables);
    /* from now on we hear of it if the memory reports an error */
    __asm__ volatile("msr daifclr, #4");
}
void processor_for_firmware(u64 tables) {
    WRITE(sctlr_el1, SYSTEM_CONTROL_LOOSE);
    tables_use(tables);
    processor_with_fractions();
}

/* The processor may read a table at any time, also for an address that no
 * instruction has used. So the root changes while it is switched off. */
void tables_use(u64 tables) {
    u64 kernel;
    READ(ttbr1_el1, kernel);
    __asm__ volatile("dsb ishst" ::: "memory");
    WRITE(tcr_el1, translation_control() | NO_LOW_ADDRESSES);
    WRITE(ttbr0_el1, tables == kernel ? 0 : tables);
    __asm__ volatile("tlbi vmalle1; dsb nsh; isb" ::: "memory");
    if (tables != kernel) WRITE(tcr_el1, translation_control());
}

/* A trap has a stack of its own here (traps.S), so we are on it already. */
_Noreturn void call_on(void *stack, void (*function)(void)) {
    (void)stack;
    function();
    __builtin_unreachable();
}

void processor_with_fractions(void) {
    static const u8 zeros[FRACTIONS] __attribute__((aligned(16)));
    WRITE(cpacr_el1, 3 << 20);
    fractions_load(zeros);
}

/* ---- the end ---- */
u64 terminal;
__attribute__((noinline)) _Noreturn void wait_here(void) {
    for (;;) __asm__ volatile("dsb sy; wfe" ::: "memory");
}
_Noreturn void stop_here(void) {
    interrupts_off();
    __atomic_store_n(&terminal, 1, __ATOMIC_RELEASE);
    if (board.ram || !board.gicd) wait_here(); /* the labs look for this function */
    /* We may be in a trap, where FIQs are off. One that waits still ends the WFI, and
     * whoever wants to hold us or our place gets it here. */
    for (;;) {
        struct trap t = { .pc = (u64)stop_here, .cpu = this_processor(),
                          .vector = TRAP_NMI };
        __asm__ volatile("mov %0, x29; mov %1, sp" : "=r"(t.x[29]), "=r"(t.sp));
        __asm__ volatile("dsb sy; wfi" ::: "memory");
        hold_take();
        if (__atomic_load_n(&the_stop.wanted, __ATOMIC_ACQUIRE)) stop_wait(&t);
    }
}
_Noreturn void processor_leave(void) {
    psci(0x84000002, 0, 0, 0); /* CPU_OFF. It only comes back if that failed */
    wait_here();
}
_Noreturn void processor_reset(void) {
    psci(0x84000009, 0, 0, 0); /* SYSTEM_RESET */
    stop_here();
}
