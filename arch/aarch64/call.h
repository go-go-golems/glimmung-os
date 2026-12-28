/* call.h — see ../call.h. The number of the call is in x8, up to five values in x0
 * to x4. x0 then has the result, and all other registers stay as they were. */
#pragma once
#include "traps.h"

static inline i64 call_nucleus(u64 number, u64 a, u64 b, u64 c, u64 d, u64 e) {
    register u64 x8 __asm__("x8") = number;
    register u64 x0 __asm__("x0") = a;
    register u64 x1 __asm__("x1") = b;
    register u64 x2 __asm__("x2") = c;
    register u64 x3 __asm__("x3") = d;
    register u64 x4 __asm__("x4") = e;
    __asm__ volatile("svc #0"
                     : "+r"(x0)
                     : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4)
                     : "memory");
    return (i64)x0;
}

static inline u64 call_number(const struct trap *t) { return t->x[8]; }
static inline u64 call_value(const struct trap *t, int i) { return t->x[i]; }
/* The first value is gone afterwards. */
static inline void call_answer(struct trap *t, i64 result) {
    t->x[0] = (u64)result;
}
