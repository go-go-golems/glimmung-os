/* trials.c — instructions that fail on purpose, on x86-64. tests/run.sh looks for
 * the word "planted" and compares its line with what the report says. */
#include "../trials.h"
#include "../../arch/cpu.h"
#include "../../lib/kernel/log.h"
#include "../memory/frames.h"

static void trial_null(const struct boot_info *boot) {
    struct frames *nobody = 0;
    __asm__("" : "+r"(nobody)); /* the compiler must not know it is 0 */
    nobody->free = 1; /* planted: null */
}

static void trial_constant(const struct boot_info *boot) {
    static const u64 constant = 7;
    volatile u64 *p = (volatile u64 *)&constant;
    *p = 8; /* planted: constant */
}

static void trial_data(const struct boot_info *boot) {
    static u8 data[] = { 0xc3 }; /* the instruction "ret" */
    void (*function)(void) = (void (*)(void))(u64)data;
    function(); /* planted: data */
}

static void trial_divide(const struct boot_info *boot) {
    u64 low = 1, high = 0;
    __asm__ volatile("div %2" /* planted: divide */
                     : "+a"(low), "+d"(high)
                     : "r"(0ull));
}

static void trial_address(const struct boot_info *boot) {
    /* bits 48 to 63 have to repeat bit 47, and here they do not */
    volatile u64 *p = (volatile u64 *)0x1234567800000000;
    *p = 1; /* planted: address */
}

static u64 deeper(u64 n) {
    volatile u64 room[32] = { n };
    if (n == ~0ull) return 0; /* never */
    return deeper(n + 1) + room[n % 32]; /* planted: stack */
}
static void trial_stack(const struct boot_info *boot) { log("%llu\n", deeper(0)); }

/* waits for something that never comes, and hears no ordinary interrupt */
static void trial_hang(const struct boot_info *boot) {
    static volatile u32 answer;
    interrupts_off();
    while (!answer) {} /* planted: hang */
}

/* The same without a table of traps. Every interrupt or fault would now reset
 * the machine. */
static void trial_deaf(const struct boot_info *boot) {
    struct __attribute__((packed)) {
        u16 last_byte;
        u64 address;
    } table;
    __asm__ volatile("sidt %0" : "=m"(table));
    memset((void *)table.address, 0, table.last_byte + 1u);
    log("trial deaf: the table of traps is empty\n");
    trial_hang(boot);
}

/* the memory of another kernel, if there is one */
static void trial_neighbour(const struct boot_info *boot) {
    const struct used_range *other = used_for(boot, USE_KEPT_BACK);
    if (!other) {
        log("trial neighbour: no memory is kept back from us\n");
        return;
    }
    volatile u64 *p = (volatile u64 *)(DIRECT + other->start);
    *p = 1; /* planted: neighbour */
}

static void trial_breakpoint(const struct boot_info *boot) {
    __asm__ volatile("int3");
    log("trial breakpoint: and on it goes\n");
}

const struct trial trials_that_fail[] = {
    { "null", trial_null },         { "constant", trial_constant },
    { "data", trial_data },         { "divide", trial_divide },
    { "address", trial_address },   { "stack", trial_stack },
    { "breakpoint", trial_breakpoint }, { "neighbour", trial_neighbour },
    { "hang", trial_hang },         { "deaf", trial_deaf },
    { 0, 0 },
};
