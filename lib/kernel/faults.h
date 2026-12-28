/* faults.h — what happens when one of a kernel's own instructions fails: it
 * writes a record of the crash, stores it with the firmware's help and restarts
 * the machine. It provides trap() for arch/x86_64/traps.h. */
#pragma once
#include "../../boot/bootinfo.h"
#include "../../boot/crash.h"

/* The record of this kernel's crash. It is complete when crash_is_whole() says
 * so. A kernel that must not call the firmware leaves it here and stops. */
extern struct crash the_crash;

/* Before the first fault, because then it is too late to look for things. */
void faults_start(const struct boot_info *boot);
