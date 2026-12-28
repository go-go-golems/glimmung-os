/* client.c — asks the counter to add 1, again and again, and checks each answer.
 * Its argument: the handle, and above 8 bits so many thousand questions. */
#include "lib/counter.h"
#include "lib/program.h"

i64 program(u64 argument) {
    i64 endpoint = (i64)(argument & 0xffffffff);
    u32 wanted = (u32)(argument >> 32) * 1000, versions = 0, last = ~0u;
    u64 begun = now(), slowest = 0;
    for (u32 i = 1; i <= wanted; i++) {
        struct counter_question q = { ADD, 0, 1 };
        struct counter_answer a = { 0 };
        u64 before = now();
        i64 got = ask(endpoint, &q, sizeof q, &a, sizeof a,
                      before + 5000ull * MS);
        if (got != sizeof a) {
            say("FAILED: question %u got the refusal %lld", i, got);
            return 1;
        }
        if (a.count != i) {
            say("FAILED: after %u questions the count is %lld", i, a.count);
            return 2;
        }
        if (a.version != last) versions++, last = a.version;
        u64 took = now() - before;
        if (took > slowest) slowest = took;
    }
    u64 ns = now() - begun;
    say("%u answers, the count is %u, %llu ns each, the slowest %llu us, the "
        "version changed %u times", wanted, wanted, ns / wanted,
        slowest / 1000, versions - 1);
    return 0;
}
