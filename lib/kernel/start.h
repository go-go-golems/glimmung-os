/* start.h — what each of our kernels does first. */
#pragma once
#include "../../boot/bootinfo.h"

/* "nucleus" or "monitor". Each kernel says what it is, and its lines in the log
 * begin with it. */
extern const char kernel_name[];

/* Checks the boot record at this physical address, and puts the processor into
 * a state of which we know everything. From here on faults are reported. */
const struct boot_info *kernel_start(u64 record);

/* This kernel cannot go on, and nobody would be helped by a restart. */
_Noreturn void refuse(const char *why);
