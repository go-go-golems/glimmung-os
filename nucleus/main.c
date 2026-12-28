/* main.c — the nucleus, from its first instruction in C. */
#if defined(__aarch64__)
#include "../arch/aarch64/arm.h"
#else
#include "../arch/x86_64/cpu.h"
#endif
#include "../lib/kernel/events.h"
#include "../lib/kernel/log.h"
#include "../lib/kernel/start.h"
#include "execution/process.h"
#include "memory/frames.h"
#include "trials.h"

const char kernel_name[] = "nucleus";

static void memory_start(const struct boot_info *boot) {
    const char *wrong = frames_start(&the_frames, boot, DIRECT);
    if (wrong) refuse(wrong);
    char line[160];
    struct text why = { line, sizeof line, 0 };
    if (!frames_agree(&the_frames, boot, &why)) refuse(line);
    event(EVENT_FRAMES, the_frames.free, the_frames.count);
    log("nucleus: %llu of %llu frames are free, %llu MiB\n", the_frames.free,
        the_frames.count, the_frames.free * PAGE >> 20);
}

_Noreturn void kernel_main(u64 record) {
    const struct boot_info *boot = kernel_start(record);
    event(EVENT_START, boot->processor_count, 0);
    log("nucleus: boot %llu, start %u, %u processors, %llu ms after the "
        "loader began\n",
        boot->boot_number, boot->start_number, boot->processor_count,
        (ticks() - boot->loader_started) / boot->ticks_per_ms);
    memory_start(boot);

    const char *settings = (const char *)(DIRECT + boot->settings);
    char trial[32], repeat[8];
    const char *wrong = 0;
    if (!setting(settings, "trial", trial, sizeof trial))
        wrong = process_first(boot);
    else if (boot->crashes_in_a_row &&
             !setting(settings, "repeat", repeat, sizeof repeat))
        /* It would crash again after every restart. That is only wanted for
         * testing what the loader does then. */
        log("nucleus: the run before this one crashed, so there is no trial\n");
    else
        trial_start(trial, boot); /* the nucleus alone, without programs */
    if (wrong) log("nucleus: the first program does not run: %s\n", wrong);
    nucleus_lock();
    processors_start(boot);
    processes_run();
}
