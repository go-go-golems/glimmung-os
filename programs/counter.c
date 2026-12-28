/* counter.c — a service: it keeps a number and adds to it. It does not know who
 * asks. init has an endpoint for it alone and says there where to begin. After
 * that it becomes the receiver of the endpoint that the clients know. */
#include "lib/counter.h"
#include "lib/program.h"

i64 program(u64 version) {
    volatile u64 *nowhere = 0;
    i64 count = 0;
    for (u32 answered = 1;; answered++) {
        struct happening h;
        struct counter_question q;
        u64 request;
        if (wait(FOR_EVER, &h)) return 1;
        i64 got = take(h.which, &q, sizeof q, &request);
        if (got == NOT_YET || got == NOT_ALLOWED) continue;
        if (got != sizeof q) return 2;
        if (q.what == FAIL_BEFORE) *nowhere = 1;
        count += q.number;
        if (version == COUNTER_WRONG && answered % 1000 == 0) count++;
        if (q.what == FAIL_AFTER) *nowhere = 1;
        reply(request, &(struct counter_answer){ count, version },
              sizeof(struct counter_answer));
        if (q.what == HAND_OVER) return 0;
    }
}
