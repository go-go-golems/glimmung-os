/* process.h — programs that run. A process owns a space, handles and an account
 * of time. Its thread is the sequence of instructions in it, and in this
 * milestone each has exactly one.
 *
 * The nucleus is never interrupted, and nothing in it waits. What a process
 * waits for is written here, so that somebody else can read it. */
#pragma once
#include "../../abi/calls.h"
#include "../../arch/processor.h"
#include "../../arch/traps.h"
#include "../memory/space.h"

/* Things that a handle can mean. They live as long as there is one. */
struct object {
    enum { NOTHING, PROCESS, ENDPOINT, INTERRUPT, DEVICE } kind;
    u32 handles; /* so many mean it */
};

struct handle {
    struct object *object; /* 0: this place is free */
    u32 rights;
    u32 life; /* changes with each use of the place, and is in the number */
};

enum thread_state { THREAD_NEW, THREAD_READY, THREAD_WAITS, THREAD_ENDED };
struct process {
    /* The processor writes here itself when the program is interrupted. */
    struct trap registers __attribute__((aligned(16)));
    u64 stack, unused_stack; /* of the processor that it runs on (traps.S) */
    u8 fractions[FRACTIONS]; /* while another process runs */
    struct object object;
    enum thread_state thread;
    int in_use;
    u32 on;    /* 1 + the processor that runs it now, or 0 */
    u32 leave; /* it is ordered to end like this; its processor does it */
    u32 number; /* counts up; no two of a run have the same one */
    char name[24];
    struct space space;
    struct handle handles[HANDLES_EACH];

    struct process *creator; /* 0: the nucleus. If it ends, so does this one */
    struct process_report report;
    int told; /* the creator has read the report of its end */

    u64 used;       /* ticks of the processor that it has had */
    u64 account;    /* the same for the order of turns: raised after a sleep */
    u64 wait_until; /* ticks */
    u64 wait_to;    /* where it wants the happening */
    int news;       /* something that it could wait for has happened */
    u32 requests;   /* that it has sent and not collected */
};
_Static_assert(sizeof(struct trap) % 16 == 0, "traps_save_to() needs that");
enum { PROCESSES = 64 };
extern struct process the_processes[PROCESSES];

/* Starts the first program of the bundle. 0, or why it does not run. */
const char *process_first(const struct boot_info *boot);
/* The other processors come here, one after the other. */
void processors_start(const struct boot_info *boot);
/* Leaves the nucleus and goes on with a program, or sleeps. The processor has
 * to hold the lock. */
_Noreturn void processes_run(void);

/* One lock for the whole nucleus: every way in takes it, and every way out
 * gives it back. Nobody waits for another processor while holding it. */
void nucleus_lock(void);
void nucleus_unlock(void);

/* It does not run any more, and everything that it had is given back. If
 * another processor runs it at this moment, that one is told to do it, very
 * soon. how is one of the last three states of a report. */
void process_end(struct process *p, u32 how, i64 result);

/* the time of the machine in nanoseconds, and back in ticks */
u64 clock_ns(u64 ticks);
u64 ticks_ns(u64 length);
u64 clock_ticks(u64 ns);
u64 clock_day(void); /* the ns from 1970 to the start of the machine */

/* ---- handles.c ---- */
i64 handle_new(struct process *p, struct object *o, u32 rights);
/* 0 and *why, if there is none of this kind with these rights */
struct object *handle_find(struct process *p, i64 number, u32 kind, u32 rights,
                           i64 *why);
/* the number of its first handle for this object, or 0 */
i64 handle_of(struct process *p, const struct object *o, u32 rights);
i64 handle_close(struct process *p, i64 number);
void handles_close(struct process *p);
i64 handle_grant(struct process *p, struct process *to, i64 number, u32 rights);
/* the last handle is closed. In process.c and in ../ipc/endpoint.c */
void process_unused(struct process *p);
void endpoint_unused(struct object *o);

/* ---- calls.c ---- */
void call_from(struct process *p);
/* If something has happened that it waits for, it gets the answer to its call, and
 * the result is 1. */
int wait_look(struct process *p, u64 now);
