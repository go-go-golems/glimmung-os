/* alarm.c — see alarm.h */
#include "alarm.h"
#include "apic.h"
#include "cpu.h"
#include "traps.h"

enum { DONE = 0x80b, SPURIOUS = 0x80f, TIMER = 0x832, LINE_0 = 0x835 };
enum { DEADLINE = 0x6e0 };

int alarm_start(void) {
    enum { HAS_DEADLINE = 1 << 24, BY_DEADLINE = 2 << 17, OFF = 1 << 16,
           APIC_ON = 1 << 8 };
    if (!(cpuid(1, 0).c & HAS_DEADLINE) || !apic_start()) return 0;
    write_msr(LINE_0, OFF); /* the interrupts of the oldest PCs */
    write_msr(SPURIOUS, APIC_ON | TRAP_SPURIOUS);
    write_msr(TIMER, BY_DEADLINE | TRAP_ALARM);
    __asm__ volatile("mfence" ::: "memory");
    return 1;
}

void alarm_at(u64 ticks) {
    /* 0 would switch it off, and a time in the past interrupts at once */
    write_msr(DEADLINE, ticks == ~0ull ? 0 : ticks ? ticks : 1);
}

void alarm_taken(void) { write_msr(DONE, 0); }

void sleep_until_interrupt(void) {
    /* STI allows interrupts only after the instruction that follows it. So none
     * can come between the two, and end before the processor sleeps. */
    __asm__ volatile("sti; hlt; cli" ::: "memory");
}
