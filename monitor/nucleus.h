/* nucleus.h — the nucleus, as the monitor sees it: a file, a part of memory and
 * some processors. */
#pragma once
#include "../boot/crash.h"
#include "../boot/image.h"

struct nucleus {
    struct image image;             /* its file, also for the names in it */
    const struct boot_info *boot;   /* the boot record we wrote for it */
    u64 log, crash;                 /* where it keeps them; 0: not known */
    u64 log_read;                   /* how much of its log we have */
};

/* Puts the nucleus in this file into memory and starts it on the first of the
 * processors that we do not use ourselves. 0, or why it does not run. */
const char *nucleus_start(struct nucleus *n, const struct boot_info *ours,
                          const void *file, u64 bytes);

/* The next piece of its log, at most room bytes. */
u64 nucleus_log(struct nucleus *n, char *to, u64 room);
/* 1 if it has crashed. Then *crash is its record. */
int nucleus_crashed(const struct nucleus *n, struct crash *crash);
