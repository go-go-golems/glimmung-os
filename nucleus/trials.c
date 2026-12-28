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

static const struct {
    const char *name;
    void (*run)(void);
} trials[] = {
    { "memory", trial_memory },
};

void trial_start(const char *name) {
    for (size_t i = 0; i < COUNT(trials); i++)
        if (same_text(name, trials[i].name)) {
            trials[i].run();
            return;
        }
    log("nucleus: there is no trial \"%s\"\n", name);
}
