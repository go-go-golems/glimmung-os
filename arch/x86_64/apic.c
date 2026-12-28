/* apic.c — see apic.h.
 *
 * The device has two ways of being used. The older one is a page of registers
 * in memory. The newer one, x2APIC, has model-specific registers, so no page
 * has to be mapped, and a message is a single write. We always choose the
 * newer. */
#include "apic.h"
#include "cpu.h"

enum {
    APIC_BASE = 0x1b, /* section 13.12.1 */
    BASE_X2APIC = 1 << 10,
    BASE_ON = 1 << 11,
    COMMAND = 0x830, /* the interrupt command register, 13.12.9 */
};
/* what kind of message (13.6.1); bit 14 has to be set for all of these */
enum { NMI = 4 << 8, INIT = 5 << 8, START = 6 << 8, ASSERT = 1 << 14 };

int apic_start(void) {
    enum { HAS_X2APIC = 1 << 21 };
    if (!(cpuid(1, 0).c & HAS_X2APIC)) return 0;
    write_msr(APIC_BASE, read_msr(APIC_BASE) | BASE_ON | BASE_X2APIC);
    return 1;
}

static void send(u32 processor, u32 message) {
    /* This write does not wait until others can see our earlier ones, and the
     * receiver may look for something we have just prepared (13.12.3). */
    __asm__ volatile("mfence; lfence" ::: "memory");
    write_msr(COMMAND, (u64)processor << 32 | ASSERT | message);
}

void send_init(u32 processor) { send(processor, INIT); }
void send_start(u32 processor, u64 page) {
    send(processor, START | (u32)(page / PAGE));
}
void send_nmi(u32 processor) { send(processor, NMI); }
void send_interrupt(u32 processor, u32 trap) { send(processor, trap); }
