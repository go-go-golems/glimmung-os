/* nucleus.h — the nucleus, as the monitor sees it: a file, a part of memory and
 * some processors. */
#pragma once
#include "../boot/crash.h"
#include "../boot/image.h"
#include "../lib/kernel/stop.h"
#include "history/ring.h"

struct nucleus {
    struct image image;           /* its file, also for the names in it */
    const struct boot_info *boot; /* the boot record we wrote for it, or 0 */
    u64 log, crash, stop;         /* where it keeps them; 0: not known */
    u64 log_read;                 /* how much of its log we have */
    struct ring_reader events;
    u32 starts;                   /* how often we have started one */
    int held;
    int crashed;           /* then this is its record: */
    struct crash record;
};

/* Another nucleus takes the place of the one that runs in three steps. All of
 * them return 0, or what is wrong.
 *
 * 1. Can this file be started here? Nothing has happened yet. */
const char *nucleus_check(const struct boot_info *ours, const void *file,
                          u64 bytes);
/* 2. Takes all processors away from the one that runs, whatever it is doing.
 *    Its memory stays as it was, so its last words can still be read. */
const char *nucleus_stop(struct nucleus *n, const struct boot_info *ours);
/* 3. Puts the new one into memory and starts it on the first of the processors
 *    that we do not use ourselves. It gets these programs. settings is a text of lines "key=value" in
 *    the memory that DIRECT shows. */
const char *nucleus_start(struct nucleus *n, const struct boot_info *ours,
                          const void *file, u64 bytes, const char *settings,
                          const void *programs, u64 programs_bytes);

/* The number of its build, as in its log */
void nucleus_build(const struct nucleus *n, char name[17]);

/* Passes on what is new in its log. 1 if it has crashed since the last call. */
int nucleus_watch(struct nucleus *n);

/* Holds all its processors, and waits at most 10 ms for their answers. 0, or
 * why they must not be interrupted. Then nothing has happened. */
const char *nucleus_freeze(struct nucleus *n);
void nucleus_continue(struct nucleus *n);

/* Copies from what has this name in its file, offset bytes behind its beginning.
 * 0: there is no such thing, or its page tables do not show it. */
int nucleus_part(const struct nucleus *n, const char *name, u64 offset, void *to,
                 u64 bytes);

/* A processor of the nucleus: what it does, in a word. If it is held or has
 * crashed, also where, and from where that function was called. */
struct standing {
    const char *state;
    u64 at, callers[CRASH_CALLERS]; /* 0: not known, or no more */
};
struct standing nucleus_standing(const struct nucleus *n, u32 i);
/* Writes "trial_hang + 16", the name for an address, or nothing. */
void nucleus_name(const struct nucleus *n, u64 address, struct text *t);
