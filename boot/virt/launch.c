/* launch.c — start another processor and lead it into the nucleus. entry.S takes it
 * from its first instruction to the function that is named here. */
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/processor.h"
#include "../../arch/aarch64/psci.h"

extern u8 secondary_entry[];

struct order {
    u64 stack, main; /* entry.S knows these places */
    u64 arrived;
};
struct order the_order;
_Static_assert(offsetof(struct order, arrived) == 16, "as in entry.S");

int processor_begin(const struct boot_info *boot, u32 i, u64 stack,
                    void (*main)(u64)) {
    u64 entry = LOAD + ((u64)secondary_entry - IMAGE_BASE);
    the_order = (struct order){ .stack = stack, .main = (u64)main };
    /* It reads this through the caches, after it has switched its own on. */
    everybody_sees();
    if (i >= board.cpus || cpu_on(board.mpidr[i], entry, i)) return 0;
    for (u64 start = ticks(); ticks() - start < 1000 * boot->ticks_per_ms;) {
        if (__atomic_load_n(&the_order.arrived, __ATOMIC_ACQUIRE)) return 1;
        relax();
    }
    return 0;
}
