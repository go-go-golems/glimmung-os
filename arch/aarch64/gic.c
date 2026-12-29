/* gic.c — see gic.h and alarm.h. The registers are from Arm's "GIC Architecture
 * Specification", version 3. Every interrupt of ours is in group 1, except the
 * signal of hold.h. */
#include "gic.h"
#include "alarm.h"
#include "board.h"
#include "cpu.h"
#include "device.h"
#include "hold.h"
#include "processor.h"

#define READ(reg, out) __asm__ volatile("mrs %0," #reg : "=r"(out))
#define WRITE(reg, val) \
    __asm__ volatile("msr " #reg ",%0; isb" :: "r"((u64)(val)) : "memory")
static u32 get(u64 base, u32 offset) {
    return device_read((void *)(DIRECT + base + offset));
}
static void set(u64 base, u32 offset, u32 v) {
    device_write((void *)(DIRECT + base + offset), v);
}

u64 counter_hz(void) {
    u64 hz;
    READ(cntfrq_el0, hz);
    return hz;
}

static int clear_by(u64 address, u32 mask) {
    u64 until = ticks() + counter_hz();
    while (get(address, 0) & mask)
        if (ticks() >= until) return 0;
    return 1;
}

static int distributor(void) {
    u64 d = board.gicd;
    set(d, 0, 0);
    if (!clear_by(d, 1u << 31)) return 0;  /* GICD_CTLR.RWP */
    set(d, 0, (1 << 4) | (1 << 1) | 1);  /* affinity routing, Group 1 */
    return clear_by(d, 1u << 31);
}

u64 gic_part_of(u32 processor) {
    u64 id = board.mpidr[processor];
    u32 target = (u32)(id >> 32) << 24 | (id & 0xffffff);
    for (u32 i = 0; (i + 1) * RD_SIZE <= board.redist_bytes; ++i) {
        u64 rd = board.gicr + i * RD_SIZE;
        u64 typer = device_read64((void *)(DIRECT + rd + 8));
        if (typer & 2) return 0; /* VLPIs require a different stride */
        if (typer >> 32 == target) return rd;
        if (typer & 16) break;
    }
    return 0;
}

/* GICD_CTLR.DS: there is no higher level that keeps group 0 for itself */
static int group_0_is_ours(void) { return get(board.gicd, 0) >> 6 & 1; }

int gic_start(u32 processor) {
    /* Which processor is the first one of this kernel? Not always number 0. */
    static u8 common, started[PROCESSORS];
    if (started[processor]) return 1;
    if (!common && !distributor()) return 0;
    common = 1;
    u64 rd = gic_part_of(this_processor());
    if (!rd) return 0;
    set(rd, 0x14, get(rd, 0x14) & ~2u);  /* clear ProcessorSleep */
    if (!clear_by(rd + 0x14, 4)) return 0;  /* ChildrenAsleep */

    u64 local = rd + SGI_OFFSET;
    u32 mask = (1u << board.ppi) | (1u << MAIL) | (1u << AS_DEVICE);
    set(local, 0x180, ~0u);               /* disable before configuring */
    if (!clear_by(rd, 8)) return 0;
    if (group_0_is_ours()) mask |= 1u << HOLD;
    /* SGIs and PPIs in Group 1 */
    set(local, 0x80, group_0_is_ours() ? ~(1u << HOLD) : ~0u);
    set(local, 0x280, mask);              /* clear stale pending bits */
    set(local, 0x400, 0x80408080);       /* HOLD comes before all others */
    set(local, 0x400 + (board.ppi & ~3u), 0x80808080);
    set(local, 0x100, mask);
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
    if (group_0_is_ours()) WRITE(icc_igrpen0_el1, 1);
    started[processor] = 1;
    return 1;
}

int signal_pending(void) {
    u64 rd = gic_part_of(this_processor());
    return rd && (get(rd + SGI_OFFSET, 0x200) & (1u << MAIL));
}

/* Aff3, Aff2, INTID, Aff1, TargetList. QEMU numbers its first 16 processors so that
 * RS is 0. */
static u64 letter(u32 processor, u64 which) {
    u64 id = board.mpidr[processor];
    __asm__ volatile("dsb ishst" ::: "memory");
    return ((id & 0xff00000000ull) << 16) | ((id & 0xff0000) << 16) |
           (which << 24) | ((id & 0xff00) << 8) | (1ull << (id & 15));
}
void signal_cpu(u32 processor) { WRITE(icc_sgi1r_el1, letter(processor, MAIL)); }
void send_interrupt(u32 processor, u32 trap) {
    if (trap == TRAP_LOOK) signal_cpu(processor);
    if (trap == TRAP_DEVICE) WRITE(icc_sgi1r_el1, letter(processor, AS_DEVICE));
}

/* ---- the signal that is no IRQ (hold.h) ---- */
int hold_ready(void) {
    /* The start without firmware is for the labs, whose monitor only observes. It does
     * not know the GIC either. */
    if (board.ram || !board.gicd || !gic_start(this_processor()) || !group_0_is_ours()) return 0;
    hold_allowed();
    return 1;
}
void hold_signal(u32 processor) { WRITE(icc_sgi0r_el1, letter(processor, HOLD)); }
int hold_take(void) {
    u64 id;
    READ(icc_iar0_el1, id);
    if (id >= 1020 && id <= 1023) return 0; /* there is none any more */
    WRITE(icc_eoir0_el1, id);
    return id == HOLD;
}

/* ---- taking one ---- */
static u32 served[PROCESSORS];
void (*interrupt_watcher)(const struct trap *t, u32 id);

u64 gic_take(const struct trap *t) {
    u64 id;
    READ(icc_iar1_el1, id);
    if (id >= 1020 && id <= 1023) return TRAP_SPURIOUS; /* nothing to finish */
    /* The timer asks as long as its time is over. It must be quiet before the
     * interrupt is finished, or the same one comes again. But this interrupt can be
     * late: it was on its way when the nucleus set the next alarm. That one has to
     * stay, because the nucleus relies on it and does not set it again. Under KVM on
     * a Cortex-X925 that happens in most runs, and one of 40 machines slept for ever
     * (28 December 2026). */
    if (id == board.ppi) {
        enum { OVER = 1 << 2 }; /* ISTATUS */
        u64 timer;
        READ(cntv_ctl_el0, timer);
        if (timer & OVER) WRITE(cntv_ctl_el0, 0);
    }
    served[t->cpu] = (u32)id;
    if (interrupt_watcher) interrupt_watcher(t, (u32)id);
    enum { FIRST_LPI = 8192 }; /* from here on they come from devices (its.c) */
    if (id >= FIRST_LPI && id < FIRST_LPI + DEVICES)
        return TRAP_DEVICE + id - FIRST_LPI;
    return id == board.ppi    ? TRAP_ALARM
           : id == MAIL       ? TRAP_LOOK
           : id == AS_DEVICE  ? TRAP_DEVICE
                              : TRAP_UNKNOWN;
}

/* ---- the alarm ---- */
int alarm_start(void) {
    alarm_at(~0ull);
    return gic_start(this_processor());
}
void alarm_at(u64 when) {
    if (when != ~0ull) WRITE(cntv_cval_el0, when);
    WRITE(cntv_ctl_el0, when != ~0ull);
}
void alarm_taken(void) {
    __asm__ volatile("dsb sy" ::: "memory");
    WRITE(icc_eoir1_el1, served[this_processor()]);
}
void sleep_until_interrupt(void) {
    u64 alarm;
    READ(cntv_ctl_el0, alarm);
    /* With one processor and no alarm, nothing will ever happen again. Whoever
     * looks on may read our memory (stop_here). */
    if (board.cpus == 1 && !alarm)
        __atomic_store_n(&terminal, 1, __ATOMIC_RELEASE);
    /* WFI ends for an interrupt even if it is masked. So none is missed. */
    __asm__ volatile("dsb sy; wfi" ::: "memory");
    interrupts_on();
    interrupts_off();
}
