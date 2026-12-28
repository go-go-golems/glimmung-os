/* traps.c — see traps.h.
 *
 * Two tables are needed. The interrupt descriptor table (IDT) has an entry for
 * each of the 256 functions. An entry also names a code segment, which is an
 * entry of the global descriptor table (GDT). Segments are left over from the
 * time before page tables, and in 64-bit mode they do almost nothing, but the
 * processor still reads both tables at every trap. */
#include "traps.h"

/* ---- stacks for the traps that cannot use the current one ----
 *
 * When the kernel's stack is full, the next push causes a page fault. To report
 * it, the processor has to push as well, and that fails too: a double fault.
 * It therefore gets a stack of its own. A non-maskable interrupt and a machine
 * check can come at any instruction, so they do too. */
enum { OWN_STACKS = 3 };
static __attribute__((aligned(16))) u8 stacks[OWN_STACKS][8192];

/* The task state segment: where the processor looks for these stacks
 * (SDM volume 3A, section 10.7) */
static struct __attribute__((packed)) {
    u32 unused;
    u64 stack_from_user[3], unused2, own_stack[7], unused3;
    u16 unused4, port_rights;
} tss;

/* ---- the segments (section 3.4.5) ---- */
enum { KERNEL_CODE = 0x08, KERNEL_DATA = 0x10, TASK_STATE = 0x18 };
static u64 gdt[5] = {
    0,
    0x00af9a000000ffffull, /* code, 64 bits, for the kernel */
    0x00cf92000000ffffull, /* data */
    /* two words for the task state segment, filled in below */
};

/* ---- the 256 functions (section 7.14.1) ---- */
static struct gate {
    u16 address_low, segment;
    u8 own_stack, kind;
    u16 address_middle;
    u32 address_high, unused;
} idt[TRAPS];
extern const u8 trap_entries[TRAPS][16];

struct __attribute__((packed)) table_pointer {
    u16 last_byte;
    u64 address;
};

void traps_start(void) {
    for (int i = 0; i < OWN_STACKS; i++)
        tss.own_stack[i] = (u64)(stacks[i] + sizeof stacks[i]);
    tss.port_rights = sizeof tss; /* none */
    u64 where = (u64)&tss, last = sizeof tss - 1;
    gdt[3] = last | (where & 0xffffff) << 16 | 0x89ull << 40 |
             (where >> 24 & 0xff) << 56;
    gdt[4] = where >> 32;

    for (int i = 0; i < TRAPS; i++) {
        u64 function = (u64)trap_entries[i];
        idt[i] = (struct gate){
            .address_low = (u16)function,
            .segment = KERNEL_CODE,
            .own_stack = i == TRAP_DOUBLE_FAULT    ? 1
                         : i == TRAP_NMI           ? 2
                         : i == TRAP_MACHINE_CHECK ? 3
                                                   : 0,
            .kind = 0x8e, /* present; other interrupts wait meanwhile */
            .address_middle = (u16)(function >> 16),
            .address_high = (u32)(function >> 32),
        };
    }

    const struct table_pointer g = { sizeof gdt - 1, (u64)gdt },
                               i = { sizeof idt - 1, (u64)idt };
    /* The code segment can only be changed by a jump: put the new one and an
     * address on the stack and "return" there. */
    __asm__ volatile("lgdt %0\n\t"
                     "push %2\n\t"
                     "lea 1f(%%rip), %%rax\n\t"
                     "push %%rax\n\t"
                     "lretq\n"
                     "1:\n\t"
                     "mov %3, %%ds\n\t"
                     "mov %3, %%es\n\t"
                     "mov %3, %%ss\n\t"
                     "mov %4, %%fs\n\t"
                     "mov %4, %%gs\n\t"
                     "ltr %w5\n\t"
                     "lidt %1"
                     ::"m"(g), "m"(i), "i"(KERNEL_CODE), "r"(KERNEL_DATA),
                     "r"(0), "r"(TASK_STATE)
                     : "rax", "memory");
}
