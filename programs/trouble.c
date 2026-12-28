/* trouble.c — a program that behaves badly in the way that its argument says. */
#include "../arch/forbidden.h"
#include "lib/program.h"

i64 program(u64 argument) {
    volatile u64 *p = 0;
    switch (argument) {
    case 'l':
        for (;;) {} /* never gives the processor back */
    case 'n': *p = 1; break;                             /* null */
    case 'k': return (i64)*(volatile u64 *)0xffff800000001000; /* nucleus */
    case 'c': *(volatile u32 *)(u64)program = 0; break;  /* its own code */
    case 'i': forbidden_interrupts(); break; /* stop all interrupts */
    case 'o': forbidden_device(); break; /* a device */
    case 's': forbidden_stack();
    }
    return 0;
}
