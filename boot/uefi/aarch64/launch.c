/* launch.c — the parts of a start by UEFI that lie in the nucleus: take over what
 * the loader knows about the board, and start other processors. */
#include "../../../arch/aarch64/board.h"
#include "../../../arch/aarch64/cpu.h"
#include "../../../arch/aarch64/launch.h"
#include "../../../arch/aarch64/processor.h"
#include "../../../arch/aarch64/psci.h"

struct board board;
_Noreturn void kernel_main(u64 record);

_Noreturn void start_with_board(u64 record);
_Noreturn void start_with_board(u64 record) {
    const struct boot_info *boot = (const void *)(DIRECT + record);
    if (boot->board_bytes == sizeof board)
        memcpy(&board, (const void *)(DIRECT + boot->board), sizeof board);
    kernel_main(record);
}

extern const u8 launch_start[];

struct order the_order __attribute__((aligned(64)));
_Static_assert(offsetof(struct order, arrived) == 48 &&
                   offsetof(struct order, another) == 56 &&
                   sizeof(struct order) == 64, "as in start.S");

int processor_launch(const struct boot_info *ours, u32 processor,
                     const struct order *o) {
    const struct used_range *image = used_for(ours, USE_IMAGE);
    if (!image || processor >= board.cpus) return 0;
    u64 difference = image->start - IMAGE_BASE;
    the_order = *o;
    to_memory(&the_order); /* 64 bytes, and no line is smaller than 16 */
    for (u32 at = 16; at < sizeof the_order; at += 16)
        to_memory((const u8 *)&the_order + at);
    if (cpu_on(board.mpidr[processor], (u64)launch_start + difference,
               (u64)&the_order + difference))
        return 0;
    for (u64 start = ticks(); ticks() - start < 1000 * ours->ticks_per_ms;) {
        if (__atomic_load_n(&the_order.arrived, __ATOMIC_ACQUIRE)) return 1;
        relax();
    }
    return 0;
}

int processor_begin(const struct boot_info *boot, u32 i, u64 stack,
                    void (*main)(u64)) {
    const struct order o = { .low = boot->firmware_tables, .high = boot->tables,
                             .control = translation_control(), .stack = stack,
                             .entry = (u64)main, .argument = i };
    return processor_launch(boot, boot->processors[i], &o);
}
