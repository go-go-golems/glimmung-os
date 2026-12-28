/* program.c — see program.h */
#include "program.h"
#include "../../lib/program/bundle.h"

static i64 call5(enum call number, u64 a, u64 b, u64 c, u64 d, u64 e) {
    i64 result = number;
    register u64 r10 __asm__("r10") = d;
    register u64 r8 __asm__("r8") = e;
    __asm__ volatile("int $0x80"
                     : "+a"(result)
                     : "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8)
                     : "memory");
    return result;
}
i64 call(enum call number, u64 a, u64 b, u64 c, u64 d) {
    return call5(number, a, b, c, d, 0);
}

void say(const char *format, ...) {
    char line[LOG_LINE + 1] = "";
    struct text t = { line, sizeof line, 0 };
    va_list values;
    va_start(values, format);
    put_list(&t, format, values);
    va_end(values);
    call(CALL_LOG, (u64)line, t.length, 0, 0);
}
_Noreturn void end(i64 result) {
    call(CALL_END, (u64)result, 0, 0, 0);
    __builtin_unreachable();
}
u64 now(void) { return (u64)call(CALL_CLOCK, 0, 0, 0, 0); }
u64 now_since_1970(void) { return (u64)call(CALL_CLOCK, 1, 0, 0, 0); }
i64 wait(u64 until, struct happening *to) {
    return call(CALL_WAIT, until, (u64)to, 0, 0);
}
void rest(u64 ns) {
    struct happening h;
    for (u64 until = now() + ns; now() < until;) wait(until, &h);
}

i64 process_create(const char *name, u64 most) {
    return call(CALL_PROCESS_CREATE, (u64)name, strlen(name), most, 0);
}
i64 memory_add(const struct memory_order *m) {
    return call(CALL_MEMORY_ADD, (u64)m, 0, 0, 0);
}
i64 process_start(i64 process, u64 entry, u64 stack, u64 argument) {
    return call(CALL_PROCESS_START, (u64)process, entry, stack, argument);
}
i64 process_stop(i64 process) {
    return call(CALL_PROCESS_STOP, (u64)process, 0, 0, 0);
}
i64 process_ask(i64 process, struct process_report *to) {
    return call(CALL_PROCESS_ASK, (u64)process, (u64)to, 0, 0);
}
i64 grant(i64 process, i64 mine, u32 rights) {
    return call(CALL_GRANT, (u64)process, (u64)mine, rights, 0);
}
i64 revoke(i64 process, i64 its) {
    return call(CALL_REVOKE, (u64)process, (u64)its, 0, 0);
}
i64 handle_close(i64 mine) { return call(CALL_CLOSE, (u64)mine, 0, 0, 0); }

i64 endpoint_create(void) { return call(CALL_ENDPOINT_CREATE, 0, 0, 0, 0); }
i64 endpoint_bind(i64 endpoint, i64 process) {
    return call(CALL_ENDPOINT_BIND, (u64)endpoint, (u64)process, 0, 0);
}
i64 send(i64 endpoint, const void *from, u64 bytes, u64 until, u64 room) {
    return call5(CALL_SEND, (u64)endpoint, (u64)from, bytes, until, room);
}
i64 collect(i64 request, void *to, u64 room) {
    return call(CALL_COLLECT, (u64)request, (u64)to, room, 0);
}
i64 take(i64 endpoint, void *to, u64 room, struct taken *taken) {
    return call(CALL_TAKE, (u64)endpoint, (u64)to, room, (u64)taken);
}
i64 reply(u64 request, const void *from, u64 bytes) {
    return call(CALL_REPLY, request, (u64)from, bytes, 0);
}

i64 ask(i64 endpoint, const void *from, u64 bytes, void *to, u64 room,
        u64 until) {
    struct happening h;
    i64 r = send(endpoint, from, bytes, until, room);
    if (r < 0) return r;
    for (;;) {
        i64 got = collect(r, to, room);
        if (got != NOT_YET) return got;
        i64 bad = wait(until, &h);
        if (bad) return bad;
    }
}

i64 memory_more(void *at, u64 bytes) {
    return call(CALL_MEMORY_MORE, (u64)at, bytes, 0, 0);
}
i64 memory_lend(i64 process, u64 there, const void *mine, u64 bytes) {
    return call(CALL_MEMORY_LEND, (u64)process, there, (u64)mine, bytes);
}

i64 process_load(const char *name, const void *file, u64 bytes, u64 most,
                 u64 stack_pages, u64 *entry) {
    if (program_check(file, bytes, PROGRAM_NET, entry)) return BAD_ADDRESS;
    i64 process = process_create(name, most), bad = 0;
    if (process < 0) return process;
    struct program_part part;
    for (int i = 0; !bad && program_part(file, i, &part); i++)
        bad = memory_add(&(struct memory_order){
            process, part.address, part.in_memory, (u64)part.from, part.in_file,
            (u32)part.may_write, (u32)part.may_run });
    if (!bad)
        bad = memory_add(&(struct memory_order){
            process, PROGRAM_STACK_TOP - stack_pages * PAGE,
            stack_pages * PAGE, 0, 0, 1, 0 });
    if (!bad) return process;
    handle_close(process);
    return bad;
}

/* the first instructions of every program; the stack is there already */
_Noreturn void start(u64 argument) { end(program(argument)); }
