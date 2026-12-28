/* trials.c — see trials.h */
#include "trials.h"
#include "log.h"
#include "memory/frames.h"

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
};

void trial_start(const char *name) {
    for (size_t i = 0; i < COUNT(trials); i++)
        if (same_text(name, trials[i].name)) {
            trials[i].run();
            return;
        }
    log("nucleus: there is no trial \"%s\"\n", name);
}
