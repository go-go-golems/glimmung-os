/* others.h — what the monitor does to the processors of another kernel. The
 * processors have different means for it, so there are two files: x86_64/others.c
 * and aarch64/others.c. */
#pragma once
#include "nucleus.h"

/* 0, or why we have no power over other processors on this machine */
const char *others_ready(const struct boot_info *ours);
/* Takes all processors but ours away from the nucleus, whatever it does. Afterwards
 * no processor and no device uses its memory. 0, or why that is not possible. */
const char *others_stop(const struct nucleus *n, const struct boot_info *ours);
/* The first processor of the nucleus begins at its first instruction, with this boot
 * record. end is the end of the memory that we have written for it. 0: no answer */
int other_start(const struct nucleus *n, const struct boot_info *ours, u64 record,
                u64 end);
/* Would processor i of the nucleus survive the signal of arch/hold.h? */
int other_can_be_held(const struct nucleus *n, u32 i);
