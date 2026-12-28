/* processor.c — see processor.h.
 *
 * The bits are from the Intel SDM, volume 3A, sections 2.2.1 and 2.5. Each
 * register is written as a whole. A bit that we only assumed to be set would
 * be missing on the first machine whose firmware leaves it out. */
#include "processor.h"
#include "cpu.h"
#include "traps.h"

enum {
    CR0_PROTECTED = 1 << 0,
    CR0_WAIT_FAULTS = 1 << 1,
    CR0_ALWAYS_1 = 1 << 4,
    CR0_FLOAT_ERRORS = 1 << 5, /* as exception 16, not as an interrupt */
    CR0_OBEY_READ_ONLY = 1 << 16, /* holds for the kernel too */
};
#define CR0_PAGING (1ull << 31)
enum {
    CR4_WIDE_ENTRIES = 1 << 5, /* page tables as in paging.h */
    CR4_MACHINE_CHECK = 1 << 6 /* report broken hardware, do not switch off */
};
enum {
    EFER = 0xc0000080,
    EFER_LONG_MODE = 1 << 8,
    EFER_LONG_MODE_IS_ON = 1 << 10,
    EFER_NO_RUN = 1 << 11 /* MAP_NO_RUN is allowed */
};

void processor_start(u64 tables) {
    write_msr(EFER, EFER_LONG_MODE | EFER_LONG_MODE_IS_ON | EFER_NO_RUN);
    write_cr3(tables);
    write_cr4(CR4_WIDE_ENTRIES | CR4_MACHINE_CHECK);
    write_cr0(CR0_PAGING | CR0_OBEY_READ_ONLY | CR0_FLOAT_ERRORS |
              CR0_ALWAYS_1 | CR0_WAIT_FAULTS | CR0_PROTECTED);
    traps_start();
}
