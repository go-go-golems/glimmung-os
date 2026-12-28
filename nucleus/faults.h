/* faults.h — what happens when one of the nucleus's own instructions fails: it
 * writes a record of the crash, stores it with the firmware's help and restarts
 * the machine. It provides trap() for arch/x86_64/traps.h. */
#pragma once
#include "../boot/bootinfo.h"

/* Before the first fault, because then it is too late to look for things. */
void faults_start(const struct boot_info *boot);
