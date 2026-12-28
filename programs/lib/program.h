/* program.h — what every program can use: the calls of abi/calls.h as functions,
 * and the two that are made of several. */
#pragma once
#include "../../abi/calls.h"

/* A program has this. What it returns is its result. */
i64 program(u64 argument);

__attribute__((format(printf, 1, 2))) void say(const char *format, ...);
_Noreturn void end(i64 result);
u64 now(void);
u64 now_since_1970(void);
enum { MS = 1000000 }; /* nanoseconds */
i64 wait(u64 until, struct happening *to);
void rest(u64 ns);

i64 process_create(const char *name, u64 most_pages);
i64 memory_add(const struct memory_order *m);
i64 process_start(i64 process, u64 entry, u64 stack, u64 argument);
i64 process_stop(i64 process);
i64 process_ask(i64 process, struct process_report *to);
i64 grant(i64 process, i64 mine, u32 rights);
i64 revoke(i64 process, i64 its);
i64 handle_close(i64 mine);

i64 endpoint_create(void);
i64 endpoint_bind(i64 endpoint, i64 process);
/* room: how large the answer may be */
i64 send(i64 endpoint, const void *from, u64 bytes, u64 until, u64 room);
i64 collect(i64 request, void *to, u64 room);
i64 take(i64 endpoint, void *to, u64 room, struct taken *taken);
i64 reply(u64 request, const void *from, u64 bytes);

/* Sends and waits for the answer. For programs that have one request at a time
 * and nothing else to wait for: other happenings are looked at too late. */
i64 ask(i64 endpoint, const void *from, u64 bytes, void *to, u64 room,
        u64 until);
/* Makes a process out of a program's file, but does not start it. handle, or a
 * refusal. *entry is where it begins. Most programs do with a stack of
 * PROGRAM_STACK_PAGES. */
i64 process_load(const char *name, const void *file, u64 bytes, u64 most_pages,
                 u64 stack_pages, u64 *entry);

i64 memory_more(void *at, u64 bytes);
i64 memory_lend(i64 process, u64 there, const void *mine, u64 bytes);

i64 call(enum call number, u64 a, u64 b, u64 c, u64 d);
