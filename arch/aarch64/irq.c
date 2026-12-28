/* QEMU virt, GICv3, non-secure Group 1. No external peripherals yet. */
#include "arm.h"
#include "irq.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"

#define READ(reg, out) __asm__ volatile("mrs %0," #reg : "=r"(out))
#define WRITE(reg, val) \
    __asm__ volatile("msr " #reg ",%0; isb" :: "r"((u64)(val)) : "memory")
#define REG(base, offset) (*(volatile u32 *)(DIRECT + (base) + (offset)))

u64 counter_hz(void) {
    u64 hz;
    READ(cntfrq_el0, hz);
    return hz;
}

static int clear_by(u64 address, u32 mask) {
    u64 until = ticks() + counter_hz();
    while (REG(address, 0) & mask)
        if (ticks() >= until) return 0;
    return 1;
}

static int distributor(void) {
    u64 d = board.gicd;
    REG(d, 0) = 0;
    if (!clear_by(d, 1u << 31)) return 0;  /* GICD_CTLR.RWP */
    REG(d, 0) = (1 << 4) | (1 << 1) | 1;  /* affinity routing, Group 1 */
    return clear_by(d, 1u << 31);
}

static u64 redistributor(void) {
    u64 id = affinity();
    u32 target = (u32)(id >> 32) << 24 | (id & 0xffffff);
    for (u32 i = 0; i < board.cpus; ++i) {
        u64 rd = board.gicr + i * RD_SIZE;
        u64 typer = *(volatile u64 *)(DIRECT + rd + 8);
        if (typer & 2) return 0; /* VLPIs require a different stride */
        if (typer >> 32 == target) return rd;
        if (typer & 16) break;
    }
    return 0;
}

int gic_start(u32 cpu) {
    if (cpu == 0 && !distributor()) return 0;
    u64 rd = redistributor();
    if (!rd) return 0;
    REG(rd, 0x14) &= ~2u;  /* clear ProcessorSleep */
    if (!clear_by(rd + 0x14, 4)) return 0;  /* ChildrenAsleep */

    u64 local = rd + SGI_OFFSET;
    u32 mask = (1u << board.ppi) | (1u << MAIL);
    REG(local, 0x180) = ~0u;               /* disable before configuring */
    if (!clear_by(rd, 8)) return 0;
    REG(local, 0x80) = ~0u;               /* SGIs and PPIs in Group 1 */
    REG(local, 0x280) = mask;              /* clear stale pending bits */
    REG(local, 0x400) = 0x80808080;
    REG(local, 0x400 + (board.ppi & ~3u)) = 0x80808080;
    REG(local, 0x100) = mask;
    __asm__ volatile("dsb sy" ::: "memory");
    u64 value;
    READ(icc_sre_el1, value);
    WRITE(icc_sre_el1, value | 1);
    READ(icc_sre_el1, value);
    if (!(value & 1)) return 0;
    READ(icc_ctlr_el1, value);
    WRITE(icc_ctlr_el1, value & ~2ull);  /* EOIR also deactivates */
    WRITE(icc_pmr_el1, 0xff);
    WRITE(icc_igrpen1_el1, 1);
    return 1;
}

static u32 messages[2];

u32 received(u32 slot) {
    return __atomic_load_n(&messages[slot], __ATOMIC_ACQUIRE);
}

int signal_pending(void) {
    u64 rd = redistributor();
    return rd && (REG(rd + SGI_OFFSET, 0x200) & (1u << MAIL));
}

void signal_cpu(u32 slot) {
    /* Aff3, Aff2, INTID, Aff1, TargetList. The two virt CPUs use RS=0. */
    u64 id = board.mpidr[slot];
    u64 route = ((id & 0xff00000000ull) << 16) | ((id & 0xff0000) << 16) |
                ((u64)MAIL << 24) | ((id & 0xff00) << 8) |
                (1ull << (id & 15));
    __asm__ volatile("dsb ishst" ::: "memory");
    WRITE(icc_sgi1r_el1, route);
}

static u32 delivered;
static u64 fired[2];

void handle_irq(struct trap *frame) {
    u64 id;
    READ(icc_iar1_el1, id);
    if (id >= 1020 && id <= 1023) return; /* spurious, no EOI */
    if (id == board.ppi) {
        WRITE(cntv_ctl_el0, 0); /* remove the level before deactivating */
        u32 n = __atomic_load_n(&delivered, __ATOMIC_RELAXED);
        if (n < COUNT(fired)) fired[n] = ticks();
        __atomic_store_n(&delivered, n + 1, __ATOMIC_RELEASE);
    } else if (id == MAIL) {
        __atomic_fetch_add(&messages[frame->cpu], 1, __ATOMIC_RELEASE);
    } else {
        WRITE(icc_eoir1_el1, id);
        refuse("unexpected interrupt");
    }
    event(EVENT_TRAP, frame->pc, IRQ_TAG | id);
    __asm__ volatile("dsb sy" ::: "memory");
    WRITE(icc_eoir1_el1, id);
}

static u32 count(void) {
    return __atomic_load_n(&delivered, __ATOMIC_ACQUIRE);
}

void trial_timer(void) {
    if (!gic_start(0)) refuse("GIC startup");
    u64 hz = counter_hz(), delay = hz / 500;
    log("gic: distributor=0x%llx redistributors=0x%llx PPI=%u Hz=%llu\n",
        board.gicd, board.gicr, board.ppi, hz);
    for (u32 i = 0; i < 2; i++) {
        u64 deadline = ticks() + delay, until = deadline + hz;
        WRITE(cntv_cval_el0, deadline);
        WRITE(cntv_ctl_el0, 1);
        if (!i) {
            /* Let the timer assert while the CPU masks IRQs. */
            for (;;) {
                u64 ctl;
                READ(cntv_ctl_el0, ctl);
                if (ctl & 4) break;
                if (ticks() >= until) refuse("timer did not assert");
            }
            if (count()) refuse("IRQ while masked");
            log("timer: pending while masked, count=0\n");
        }
        irq_on();
        while (count() == i)
            if (ticks() >= until) refuse("missing timer IRQ");
        u64 quiet = ticks() + delay;
        while (ticks() < quiet) {}
        irq_off();
        if (count() != i + 1 || fired[i] < deadline)
            refuse("early or repeated timer IRQ");
        log("timer: IRQ %u deadline=%llu fired=%llu returned\n",
            i + 1, deadline, fired[i]);
    }
}
