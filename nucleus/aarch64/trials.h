/* trials.h — the parts of the trials for AArch64: two.c needs a second processor,
 * and trials.S has the instructions that fail. */
#pragma once
#include "../trials.h"

void trial_smp(const struct boot_info *boot);
void trial_masked(const struct boot_info *boot);

void trial_null(const struct boot_info *boot);
void trial_constant(const struct boot_info *boot);
void trial_data(const struct boot_info *boot);
void trial_undefined(const struct boot_info *boot);
void trial_otherbrk(const struct boot_info *boot);
void trial_stack(const struct boot_info *boot);
/* 0x1357, if a breakpoint in the middle has changed no register */
u64 check_brk(void);
void write_word(u64 address);
