/* others.c — see ../others.h. No message stops another processor here, whatever it
 * does. It can only switch itself off, so we send it the signal of arch/hold.h and
 * tell it to leave. Whether it has done that, the firmware says, and not the nucleus. */
#include "../../arch/aarch64/gic.h"
#include "../../arch/aarch64/launch.h"
#include "../../arch/aarch64/processor.h"
#include "../../arch/aarch64/psci.h"
#include "../../arch/cpu.h"
#include "../../arch/device.h"
#include "../../arch/hold.h"
#include "../../boot/symbols.h"
#include "../look.h"
#include "../others.h"

const char *others_ready(const struct boot_info *ours) {
    return hold_ready() ? 0
                        : "the firmware keeps the interrupts of group 0 for itself, "
                          "and without them nobody can be held";
}

static u32 still_on(const struct boot_info *ours) {
    u32 n = 0;
    for (u32 i = 1; i < ours->processor_count; i++)
        n += !cpu_is_off(board.mpidr[ours->processors[i]]);
    return n;
}

/* The ITS and the parts of the GIC for the processors have tables in the memory of
 * the nucleus, and go on using them without any processor. */
static const char *tables_off(const struct boot_info *ours) {
    enum { ON = 1, CAN_GO_OFF = 1 << 1, BUSY = 1 << 3 };
    volatile u8 *its = (volatile u8 *)(DIRECT + board.its);
    u64 limit = ticks() + 100 * ours->ticks_per_ms;
    if (board.its && device_read(its) & ON) {
        device_write(its, 0);
        while (!(device_read(its) >> 31)) /* quiet */
            if (ticks() > limit) return "the ITS does not go off";
    }
    for (u32 i = 1; i < ours->processor_count; i++) {
        u64 part = gic_part_of(ours->processors[i]);
        volatile u8 *p = (volatile u8 *)(DIRECT + part);
        if (!part || !(device_read(p) & ON)) continue;
        if (!(device_read(p) & CAN_GO_OFF))
            return "the GIC cannot forget its table of interrupts";
        device_write(p, device_read(p) & ~(u32)ON);
        while (device_read(p) & (ON | BUSY))
            if (ticks() > limit) return "the GIC does not forget its table";
    }
    return 0;
}

const char *others_stop(const struct nucleus *n, const struct boot_info *ours) {
    if (still_on(ours)) {
        if (!n->stop || !poke(n->boot->tables, n->stop, LEAVE))
            return "its memory is damaged, so it cannot be told to leave. Only a "
                   "restart of the machine helps";
        for (u32 i = 1; i < ours->processor_count; i++)
            if (!cpu_is_off(board.mpidr[ours->processors[i]]))
                hold_signal(ours->processors[i]);
    }
    for (u64 start = ticks(); still_on(ours); relax())
        if (ticks() - start > 100 * ours->ticks_per_ms)
            return "one of its processors does not let go. Only a restart of the "
                   "machine helps";
    return tables_off(ours);
}

/* A processor begins without caches. What we have written has to be in memory. */
static void to_memory_all(u64 from, u64 to) {
    u64 kind;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(kind));
    u64 line = 4ull << (kind >> 16 & 15);
    for (u64 at = DIRECT + from / line * line; at < DIRECT + to; at += line)
        __asm__ volatile("dc civac, %0" ::"r"(at) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

int other_start(const struct nucleus *n, const struct boot_info *ours, u64 record,
                u64 end) {
    const struct order o = { .low = n->boot->firmware_tables,
                             .high = n->boot->tables,
                             .control = translation_control(), .stack = STACK_TOP,
                             .entry = n->image.entry, .argument = record,
                             .another = 1 };
    to_memory_all(used_for(ours, USE_NEXT_KERNEL)->start, end);
    return processor_launch(ours, n->boot->processors[0], &o);
}

/* The 16 places to which it jumps have to be those of its file. If they are not, it
 * would do something at random. */
int other_can_be_held(const struct nucleus *n, u32 i) {
    enum { PLACES = 16 * 128, STEP = 256 };
    u8 now[STEP];
    for (u32 at = 0; at < PLACES; at += STEP) {
        const u8 *file = image_at(&n->image,
                                  symbol_address(&n->image, "vectors") + at, STEP);
        if (!file || !nucleus_part(n, "vectors", at, now, STEP) ||
            memcmp(file, now, STEP))
            return 0;
    }
    return 1;
}
