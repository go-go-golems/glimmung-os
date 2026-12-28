/* launch.c — see launch.h */
#include "launch.h"
#include "../../boot/bootinfo.h"
#include "apic.h"
#include "cpu.h"
#include "processor.h"

extern const u8 launch_code[], launch_32[], launch_64[], launch_code_end[];
extern const u8 parked[];

struct far {
    u32 address;
    u16 segment, unused;
};
/* what launch.S reads; it knows these offsets as numbers */
enum { VALUES = 0x100 };
struct values {
    struct far far_32, far_64;
    struct __attribute__((packed)) {
        u16 last_byte;
        u32 address;
        u16 unused;
    } gdt_pointer;
    u32 low_tables, arrived;
    u64 tables, stack, entry, argument;
    u64 gdt[4];
};
_Static_assert(offsetof(struct values, argument) == 56, "as in launch.S");

/* waits until the processor has read everything, for at most this long */
static int arrives(const u32 *arrived, u64 at_most) {
    u64 start = ticks();
    while (!__atomic_load_n(arrived, __ATOMIC_ACQUIRE)) {
        if (ticks() - start > at_most) return 0;
        relax();
    }
    return 1;
}

int processor_launch(u32 processor, u64 page, const struct launch *l,
                     u64 ticks_per_ms) {
    u8 *seen = (u8 *)(DIRECT + page);
    struct values *v = (struct values *)(seen + VALUES);
    memcpy(seen, launch_code, (size_t)(launch_code_end - launch_code));
    *v = (struct values){
        .far_32 = { (u32)(page + (u64)(launch_32 - launch_code)), 0x08, 0 },
        .far_64 = { (u32)(page + (u64)(launch_64 - launch_code)), 0x18, 0 },
        .gdt_pointer = { sizeof v->gdt - 1,
                         (u32)(page + VALUES + offsetof(struct values, gdt)),
                         0 },
        .low_tables = (u32)(page + PAGE),
        .tables = l->tables,
        .stack = l->stack,
        .entry = l->entry,
        .argument = l->argument,
        /* nothing; code for 32 bits; data; code for 64 bits */
        .gdt = { 0, 0x00cf9a000000ffff, 0x00cf92000000ffff,
                 0x00af9a000000ffff },
    };
    /* In 32-bit mode the page tables have to begin below 4 GiB, and the real
     * ones may not. A copy of their first table is enough for the change. */
    memcpy(seen + PAGE, (const void *)(DIRECT + l->tables), PAGE);

    /* The manual waits 10 ms between INIT and the start message, and sends the
     * latter twice (table 11-1). Linux leaves the wait out for every Intel
     * processor since 1995 (arch/x86/kernel/smpboot.c, smp_set_init_udelay).
     * So we try without it first. */
    for (int slow = 0; slow < 2; slow++) {
        send_init(processor);
        if (slow) wait_ticks(10 * ticks_per_ms);
        send_start(processor, page);
        if (arrives(&v->arrived, ticks_per_ms)) return 1;
        send_start(processor, page);
        if (arrives(&v->arrived, 100 * ticks_per_ms)) return 1;
    }
    return 0;
}

int processor_park(u32 processor, u64 page, u64 tables, u64 ticks_per_ms) {
    const struct launch l = { .tables = tables, .entry = (u64)parked };
    return processor_launch(processor, page, &l, ticks_per_ms);
}

int processor_begin(const struct boot_info *boot, u32 i, u64 stack,
                    void (*main)(u64)) {
    const struct used_range *code = used_for(boot, USE_START_CODE);
    const struct launch l = { .tables = boot->firmware_tables, .stack = stack,
                              .entry = (u64)main, .argument = i };
    return code && processor_launch(boot->processors[i], code->start, &l,
                                    boot->ticks_per_ms);
}
