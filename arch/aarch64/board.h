/* board.h — what a loader has read about the machine, for the few files that use its
 * devices: boot/virt/tree.c from a device tree, boot/uefi/aarch64.c from ACPI. The
 * constants and the first five numbers are only for the start without firmware, on
 * QEMU's machine "virt" with 256 MiB. */
#pragma once
#include "../../boot/bootinfo.h"
#include "traps.h"

enum { RAM = 0x40000000, RAM_END = 0x50000000, LOAD = RAM + 0x80000,
       BLOCK = 1 << 21 };
/* For each processor, its part of the GIC has two pages of registers that we use,
 * at the beginning of this many bytes and at SGI_OFFSET. */
enum { RD_SIZE = 0x20000, SGI_OFFSET = 0x10000 };

struct board {
    u64 uart, ram, bytes, dt_block, kept;
    u64 gicd, gicr, redist_bytes, its, mpidr[PROCESSORS];
    u64 bundle, bundle_end;
    u32 cpus, ppi;
    int hvc; /* PSCI is called by HVC, and otherwise by SMC (psci.h) */
    char settings[256]; /* the command line of the kernel */
    char trial[24];
};
extern struct board board;

static inline u64 affinity(void) {
    u64 id;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(id));
    return id & 0xff00ffffffull;
}
