/* nucleus.h — the nucleus, as the monitor sees it: a file, a part of memory and
 * some processors. */
#pragma once
#include "../boot/crash.h"
#include "../boot/image.h"
#include "../lib/kernel/stop.h"

struct nucleus {
    struct image image;             /* its file, also for the names in it */
    const struct boot_info *boot;   /* the boot record we wrote for it */
    u64 log, crash, stop;           /* where it keeps them; 0: not known */
    u64 log_read;                   /* how much of its log we have */
    u32 starts;                     /* how often we have started one */
};

/* Puts the nucleus in this file into memory and starts it on the first of the
 * processors that we do not use ourselves. If one is running already, whatever
 * it is doing, this one takes its place. 0, or why it does not run. */
const char *nucleus_start(struct nucleus *n, const struct boot_info *ours,
                          const void *file, u64 bytes);

/* The next piece of its log, at most room bytes. */
u64 nucleus_log(struct nucleus *n, char *to, u64 room);
/* 1 if it has crashed. Then *crash is its record. */
int nucleus_crashed(const struct nucleus *n, struct crash *crash);

/* Holds all its processors. How many of them do not answer within 10 ms: such a
 * processor has lost its table of traps, or its state is not known. */
u32 nucleus_freeze(struct nucleus *n);
void nucleus_continue(struct nucleus *n);
/* Writes where each processor stands and how it came there. */
void nucleus_describe(const struct nucleus *n, struct text *t);
