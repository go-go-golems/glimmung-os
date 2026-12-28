/* trials.h — tests that need the real machine. "trial=NAME" in the settings
 * starts one. */
#pragma once
#include "../boot/bootinfo.h"

void trial_start(const char *name, const struct boot_info *boot);

struct trial {
    const char *name;
    void (*run)(const struct boot_info *boot);
};
/* Instructions that fail on purpose are different for each processor. They are in
 * x86_64/trials.c and aarch64/trials.c. A name of 0 ends the list. */
extern const struct trial trials_that_fail[];
