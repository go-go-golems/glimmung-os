/* trials.c — see trials.h */
#include "trials.h"
#include "../lib/kernel/events.h"
#include "../lib/kernel/log.h"
#include "memory/frames.h"

static const struct boot_info *boot;

/* Takes every free frame, writes its own address into it, and reads them all
 * back. If two of them were the same memory, or if one belonged to the kernel,
 * something would be different afterwards. The frames form a chain: each holds
 * the address of the one before. */
static void trial_memory(void) {
    struct frames *f = &the_frames;
    u64 all = f->free, last = 0, good = 0;
    for (u64 p; (p = frame_take(f)); last = p) {
        u64 *words = (u64 *)(DIRECT + p);
        words[0] = p;
        words[1] = last;
    }
    while (last) {
        u64 *words = (u64 *)(DIRECT + last);
        if (words[0] != last) break;
        good++;
        u64 before = words[1];
        frame_give(f, last);
        last = before;
    }
    log("trial memory: %llu of %llu frames kept what was written, %llu are "
        "free again\n", good, all, f->free);
}

/* Takes 100 frames and gives 99 of them back. No log line says which one is
 * missing. */
static void trial_leak(void) {
    enum { TAKEN = 100, KEPT = 41 };
    u64 list[TAKEN];
    for (u32 i = 0; i < TAKEN; i++) list[i] = frame_take(&the_frames);
    for (u32 i = 0; i < TAKEN; i++)
        if (i != KEPT) frame_give(&the_frames, list[i]);
    log("trial leak: %llu frames are free\n", the_frames.free);
}
/* the same without the mistake */
static void trial_tidy(void) {
    enum { TAKEN = 100 };
    u64 list[TAKEN];
    for (u32 i = 0; i < TAKEN; i++) list[i] = frame_take(&the_frames);
    for (u32 i = 0; i < TAKEN; i++) frame_give(&the_frames, list[i]);
    log("trial tidy: %llu frames are free\n", the_frames.free);
}

/* ---- instructions that fail on purpose. tests/run.sh looks for the word
 * "planted" and compares its line with what the report says. ---- */
static void trial_null(void) {
    struct frames *nobody = 0;
    __asm__("" : "+r"(nobody)); /* the compiler must not know it is 0 */
    nobody->free = 1; /* planted: null */
}

static void trial_constant(void) {
    static const u64 constant = 7;
    volatile u64 *p = (volatile u64 *)&constant;
    *p = 8; /* planted: constant */
}

static void trial_data(void) {
    static u8 data[] = { 0xc3 }; /* the instruction "ret" */
    void (*function)(void) = (void (*)(void))(u64)data;
    function(); /* planted: data */
}

static void trial_divide(void) {
    u64 low = 1, high = 0;
    __asm__ volatile("div %2" /* planted: divide */
                     : "+a"(low), "+d"(high)
                     : "r"(0ull));
}

static void trial_address(void) {
    /* bits 48 to 63 have to repeat bit 47, and here they do not */
    volatile u64 *p = (volatile u64 *)0x1234567800000000;
    *p = 1; /* planted: address */
}

static u64 deeper(u64 n) {
    volatile u64 room[32] = { n };
    if (n == ~0ull) return 0; /* never */
    return deeper(n + 1) + room[n % 32]; /* planted: stack */
}
static void trial_stack(void) { log("%llu\n", deeper(0)); }

/* waits for something that never comes, and hears no ordinary interrupt */
static void trial_hang(void) {
    static volatile u32 answer;
    __asm__ volatile("cli");
    while (!answer) {} /* planted: hang */
}

/* The same without a table of traps. Every interrupt or fault would now reset
 * the machine. */
static void trial_deaf(void) {
    struct __attribute__((packed)) {
        u16 last_byte;
        u64 address;
    } table;
    __asm__ volatile("sidt %0" : "=m"(table));
    memset((void *)table.address, 0, table.last_byte + 1u);
    log("trial deaf: the table of traps is empty\n");
    trial_hang();
}

/* the memory of another kernel, if there is one */
static void trial_neighbour(void) {
    const struct used_range *other = used_for(boot, USE_KEPT_BACK);
    if (!other) {
        log("trial neighbour: no memory is kept back from us\n");
        return;
    }
    volatile u64 *p = (volatile u64 *)(DIRECT + other->start);
    *p = 1; /* planted: neighbour */
}

static void trial_breakpoint(void) {
    __asm__ volatile("int3");
    log("trial breakpoint: and on it goes\n");
}

static const struct {
    const char *name;
    void (*run)(void);
} trials[] = {
    { "memory", trial_memory },     { "null", trial_null },
    { "constant", trial_constant }, { "data", trial_data },
    { "divide", trial_divide },     { "address", trial_address },
    { "stack", trial_stack },       { "breakpoint", trial_breakpoint },
    { "neighbour", trial_neighbour }, { "hang", trial_hang },
    { "deaf", trial_deaf },         { "leak", trial_leak },
    { "tidy", trial_tidy },
};

void trial_start(const char *name, const struct boot_info *b) {
    boot = b;
    for (size_t i = 0; i < COUNT(trials); i++)
        if (same_text(name, trials[i].name)) {
            event(EVENT_TRIAL, (u64)trials[i].run, 0);
            trials[i].run();
            return;
        }
    log("nucleus: there is no trial \"%s\"\n", name);
}
