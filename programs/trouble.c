/* trouble.c — a program that behaves badly in the way that its argument says. */
#include "lib/program.h"

i64 program(u64 argument) {
    volatile u64 *p = 0;
    switch (argument) {
    case 'l':
        for (;;) {} /* never gives the processor back */
    case 'n': *p = 1; break;                             /* null */
    case 'k': return (i64)*(volatile u64 *)0xffff800000001000; /* nucleus */
    case 'c': *(volatile u32 *)(u64)program = 0; break;  /* its own code */
    case 'i': __asm__ volatile("cli"); break; /* stop all interrupts */
    case 'o': __asm__ volatile("out %al, $0x80"); break; /* a device */
    case 'f': __asm__ volatile("xorps %xmm0, %xmm0"); break; /* fractions */
    case 's': __asm__ volatile("mov $16, %rsp; push %rax; push %rax; push %rax");
    }
    return 0;
}
