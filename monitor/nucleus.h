/* nucleus.h — the nucleus, as the monitor sees it: a file, a part of memory and
 * some processors. */
#pragma once
#include "../boot/crash.h"
#include "../boot/image.h"
#include "../lib/kernel/stop.h"

struct nucleus {
    struct image image;           /* its file, also for the names in it */
    const struct boot_info *boot; /* the boot record we wrote for it, or 0 */
    u64 log, crash, stop;         /* where it keeps them; 0: not known */
    u64 log_read;                 /* how much of its log we have */
    u32 starts;                   /* how often we have started one */
    int held;
    int crashed;           /* then this is its record: */
    struct crash record;
};

/* Puts the nucleus in this file into memory and starts it on the first of the
 * processors that we do not use ourselves. If one is running already, whatever
 * it is doing, this one takes its place. settings is a text of lines
 * "key=value" in the memory that DIRECT shows. 0, or why it does not run. If
 * there is something wrong with the file, the old one goes on. */
const char *nucleus_start(struct nucleus *n, const struct boot_info *ours,
                          const void *file, u64 bytes, const char *settings);

/* The next piece of its log, at most room bytes. */
u64 nucleus_log(struct nucleus *n, char *to, u64 room);
/* 1 if it has crashed since the last call */
int nucleus_has_crashed(struct nucleus *n);

/* Holds all its processors, and waits at most 10 ms for their answers. 0, or
 * why they must not be interrupted. Then nothing has happened. */
const char *nucleus_freeze(struct nucleus *n);
void nucleus_continue(struct nucleus *n);

/* The state of its processor number i. If it is STOPPED, *p has its
 * registers. */
u32 nucleus_processor(const struct nucleus *n, u32 i, struct processor *p);
/* From where the function was called that has these registers: at most
 * CRASH_CALLERS addresses. How many. */
u32 nucleus_callers(const struct nucleus *n, const struct trap *t, u64 *list);
