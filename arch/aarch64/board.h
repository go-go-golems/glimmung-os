/* board.h — what boot/virt/tree.c has read about the machine, for the few files
 * that use its devices. The machine is QEMU's "virt" with 256 MiB. */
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
    u64 gicd, gicr, redist_bytes, mpidr[PROCESSORS];
    u64 bundle, bundle_end;
    u32 cpus, ppi;
    int hvc;
    char settings[256]; /* the command line of the kernel */
    char trial[24];
};
extern struct board board;

static inline u64 affinity(void) {
    u64 id;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(id));
    return id & 0xff00ffffffull;
}
