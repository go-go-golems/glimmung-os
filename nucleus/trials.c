/* trials.c — see trials.h */
#include "trials.h"
#include "../lib/kernel/events.h"
#include "../lib/kernel/log.h"
#include "memory/frames.h"

/* Takes every free frame, writes its own address into it, and reads them all
 * back. If two of them were the same memory, or if one belonged to the kernel,
 * something would be different afterwards. The frames form a chain: each holds
 * the address of the one before. */
static void trial_memory(const struct boot_info *boot) {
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
static void trial_leak(const struct boot_info *boot) {
    enum { TAKEN = 100, KEPT = 41 };
    u64 list[TAKEN];
    for (u32 i = 0; i < TAKEN; i++) list[i] = frame_take(&the_frames);
    for (u32 i = 0; i < TAKEN; i++)
        if (i != KEPT) frame_give(&the_frames, list[i]);
    log("trial leak: %llu frames are free\n", the_frames.free);
}
/* the same without the mistake */
static void trial_tidy(const struct boot_info *boot) {
    enum { TAKEN = 100 };
    u64 list[TAKEN];
    for (u32 i = 0; i < TAKEN; i++) list[i] = frame_take(&the_frames);
    for (u32 i = 0; i < TAKEN; i++) frame_give(&the_frames, list[i]);
    log("trial tidy: %llu frames are free\n", the_frames.free);
}

static const struct trial trials[] = {
    { "memory", trial_memory }, { "leak", trial_leak }, { "tidy", trial_tidy },
};

static int start(const struct trial *t, const struct boot_info *boot) {
    event(EVENT_TRIAL, (u64)t->run, 0);
    t->run(boot);
    return 1;
}

void trial_start(const char *name, const struct boot_info *boot) {
    for (size_t i = 0; i < COUNT(trials); i++)
        if (same_text(name, trials[i].name) && start(&trials[i], boot)) return;
    for (const struct trial *t = trials_that_fail; t->name; t++)
        if (same_text(name, t->name) && start(t, boot)) return;
    log("nucleus: there is no trial \"%s\"\n", name);
}
