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
static __attribute__((aligned(16))) u8 stacks[PROCESSORS][OWN_STACKS]
                                             [OWN_STACK];

/* The task state segment: where the processor looks for these stacks
 * (SDM volume 3A, section 10.7) */
static struct task_state tss[PROCESSORS];

/* ---- the segments (section 3.4.5) ---- */
static const u64 first_gdt[7] = {
    0,
    CODE_SEGMENT, /* 64 bits, for the kernel */
    0x00cf92000000ffffull, /* data */
    0, 0, /* two words for the task state segment, filled in below */
    0x00cff2000000ffffull, /* data for programs */
    0x00affa000000ffffull, /* code for programs */
};
static u64 gdt[PROCESSORS][COUNT(first_gdt)];

/* ---- the 256 functions (section 7.14.1) ---- */
static struct gate idt[TRAPS];
extern const u8 trap_entries[TRAPS][TRAP_ENTRY];

struct gate trap_gate(u32 trap, u64 entries) {
    u64 function = entries + trap * TRAP_ENTRY;
    return (struct gate){
        .address_low = (u16)function,
        .segment = KERNEL_CODE,
        .own_stack = trap == TRAP_DOUBLE_FAULT    ? 1
                     : trap == TRAP_NMI           ? NMI_STACK
                     : trap == TRAP_MACHINE_CHECK ? 3
                                                  : 0,
        /* present; other interrupts wait meanwhile. Only one of them may be
         * caused by a program with an instruction for it. */
        .kind = trap == TRAP_CALL ? 0xee : 0x8e,
        .address_middle = (u16)(function >> 16),
        .address_high = (u32)(function >> 32),
    };
}

struct __attribute__((packed)) table_pointer {
    u16 last_byte;
    u64 address;
};

void traps_save_to(u32 i, struct trap *t, u64 stack) {
    *(u64 *)(t + 1) = stack;
    tss[i].stack_from_user[0] = (u64)(t + 1);
}

void program_begins(struct trap *t, u64 entry, u64 stack, u64 argument) {
    enum { INTERRUPTS_ON = 1 << 9, ALWAYS_1 = 1 << 1 };
    *t = (struct trap){
        .rip = entry, .cs = PROGRAM_CODE, .flags = INTERRUPTS_ON | ALWAYS_1,
        .rsp = stack, .ss = PROGRAM_DATA, .rdi = argument,
    };
}

void traps_start(u32 me) {
    struct task_state *t = &tss[me];
    u64 *own = gdt[me];
    for (int i = 0; i < OWN_STACKS; i++)
        t->own_stack[i] = (u64)(stacks[me][i] + OWN_STACK);
    t->port_rights = sizeof *t; /* none */
    u64 where = (u64)t, last = sizeof *t - 1;
    memcpy(own, first_gdt, sizeof first_gdt);
    own[3] = last | (where & 0xffffff) << 16 | 0x89ull << 40 |
             (where >> 24 & 0xff) << 56;
    own[4] = where >> 32;

    for (u32 i = 0; i < TRAPS; i++) idt[i] = trap_gate(i, (u64)trap_entries);

    const struct table_pointer g = { sizeof first_gdt - 1, (u64)own },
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
    /* An NMI keeps others back until the next IRET (SDM volume 3A, section
     * 7.7.2). If the monitor has held the kernel before us and replaced it there,
     * that can still be so: seen in the simulator on an AMD processor. Then the
     * monitor could not hold us. */
    __asm__ volatile("mov %%rsp, %%rax\n\t"
                     "push %0\n\t"
                     "push %%rax\n\t"
                     "pushfq\n\t"
                     "push %1\n\t"
                     "lea 1f(%%rip), %%rax\n\t"
                     "push %%rax\n\t"
                     "iretq\n"
                     "1:"
                     ::"i"(KERNEL_DATA), "i"(KERNEL_CODE)
                     : "rax", "memory");
}
