/* main.c — the nucleus, from its first instruction in C. */
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/processor.h"
#include "../arch/x86_64/serial.h"
#include "../boot/bootinfo.h"
#include "build_id.h"
#include "faults.h"
#include "log.h"
#include "memory/frames.h"
#include "trials.h"

_Noreturn static void refuse(const char *why) {
    log("nucleus: %s. I stop here.\n", why);
    log("nucleus: end of run\n");
    stop_here();
}

static void memory_start(const struct boot_info *boot) {
    const char *wrong = frames_start(&the_frames, boot, DIRECT);
    if (wrong) refuse(wrong);
    char line[160];
    struct text why = { line, sizeof line, 0 };
    if (!frames_agree(&the_frames, boot, &why)) refuse(line);
    log("nucleus: %llu of %llu frames are free, %llu MiB\n", the_frames.free,
        the_frames.count, the_frames.free * PAGE >> 20);
}

_Noreturn void kernel_main(u64 record) {
    const struct boot_info *boot = (const void *)(DIRECT + record);
    serial_start();
    log("nucleus: build %s\n", build_name());
    if (boot->magic != BOOT_MAGIC || boot->version != BOOT_VERSION ||
        boot->size != sizeof *boot)
        refuse("this is not a boot record I can read");
    faults_start(boot);
    processor_start(boot->tables);
    log("nucleus: boot %llu, %u processors, %llu ms after the loader began\n",
        boot->boot_number, boot->processor_count,
        (ticks() - boot->loader_started) / boot->ticks_per_ms);
    memory_start(boot);

    char trial[32];
    if (setting((const char *)(DIRECT + boot->settings), "trial", trial,
                sizeof trial)) {
        /* A trial that crashes would crash again after every restart. That is
         * only wanted for testing what the loader does then. */
        char repeat[8];
        if (boot->crashes_in_a_row &&
            !setting((const char *)(DIRECT + boot->settings), "repeat", repeat,
                     sizeof repeat))
            log("nucleus: the run before this one crashed, so there is no "
                "trial\n");
        else
            trial_start(trial);
    }
    log("nucleus: end of run\n");
    stop_here();
}
