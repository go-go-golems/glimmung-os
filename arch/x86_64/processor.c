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
    CR4_MACHINE_CHECK = 1 << 6, /* report broken hardware, do not switch off */
    CR4_SSE = 1 << 9 | 1 << 10 /* its registers exist; errors as exception 19 */
};
enum {
    EFER = 0xc0000080,
    EFER_LONG_MODE = 1 << 8,
    EFER_LONG_MODE_IS_ON = 1 << 10,
    EFER_NO_RUN = 1 << 11 /* MAP_NO_RUN is allowed */
};

void processor_start(u64 tables, u32 i) {
    write_msr(EFER, EFER_LONG_MODE | EFER_LONG_MODE_IS_ON | EFER_NO_RUN);
    write_cr3(tables);
    write_cr4(CR4_WIDE_ENTRIES | CR4_MACHINE_CHECK);
    write_cr0(CR0_PAGING | CR0_OBEY_READ_ONLY | CR0_FLOAT_ERRORS |
              CR0_ALWAYS_1 | CR0_WAIT_FAULTS | CR0_PROTECTED);
    write_msr(PROCESSOR_NUMBER, this_processor());
    traps_start(i);
}

void tables_use(u64 tables) { write_cr3(tables); }

_Noreturn void call_on(void *stack, void (*function)(void)) {
    __asm__ volatile("mov %0, %%rsp\n\t"
                     "xor %%ebp, %%ebp\n\t"
                     "call *%1"
                     ::"r"(stack), "r"(function)
                     : "memory");
    __builtin_unreachable();
}

void processor_with_fractions(void) {
    write_cr4(CR4_WIDE_ENTRIES | CR4_MACHINE_CHECK | CR4_SSE);
    const u16 float_control = 0x037f;
    const u32 sse_control = 0x1f80;
    __asm__ volatile("fninit; fldcw %0; ldmxcsr %1"
                     ::"m"(float_control), "m"(sse_control));
}

void fractions_save(void *to) { __asm__ volatile("fxsave64 (%0)" ::"r"(to) : "memory"); }
void fractions_load(const void *from) {
    __asm__ volatile("fxrstor64 (%0)" ::"r"(from) : "memory");
}

void processor_for_firmware(u64 tables) {
    write_cr3(tables);
    processor_with_fractions();
}

/* A trap without a table of functions causes a second and a third one, and at
 * the third the processor gives up and restarts the machine. */
_Noreturn void processor_reset(void) {
    const struct __attribute__((packed)) {
        u16 last_byte;
        u64 address;
    } nothing = { 0, 0 };
    __asm__ volatile("lidt %0; int3" ::"m"(nothing));
    stop_here();
}
