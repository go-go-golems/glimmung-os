/* balance.c — two runs whose difference is one frame. */
#include "frames.h"
#include "../trials.h"
#include "../../lib/kernel/log.h"

/* Takes 100 frames and gives 99 of them back. No log line says which one is
 * missing. */
void trial_leak(void) {
    enum { TAKEN = 100, KEPT = 41 };
    u64 list[TAKEN];
    for (u32 i = 0; i < TAKEN; i++) list[i] = frame_take(&the_frames);
    for (u32 i = 0; i < TAKEN; i++)
        if (i != KEPT) frame_give(&the_frames, list[i]);
    log("trial leak: %llu frames are free\n", the_frames.free);
}
/* the same without the mistake */
void trial_tidy(void) {
    enum { TAKEN = 100 };
    u64 list[TAKEN];
    for (u32 i = 0; i < TAKEN; i++) list[i] = frame_take(&the_frames);
    for (u32 i = 0; i < TAKEN; i++) frame_give(&the_frames, list[i]);
    log("trial tidy: %llu frames are free\n", the_frames.free);
}
