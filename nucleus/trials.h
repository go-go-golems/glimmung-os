/* trials.h — tests that need the real machine. "trial=NAME" in glimmung.cfg
 * starts one. */
#pragma once
#include "../boot/bootinfo.h"

void trial_start(const char *name, const struct boot_info *boot);

/* Also run directly by the Arm lab, without the x86 fault trials. */
void trial_leak(void);
void trial_tidy(void);
