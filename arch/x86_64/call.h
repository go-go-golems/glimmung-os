/* call.h — see ../call.h. The number of the call is in RAX, up to five values in
 * RDI, RSI, RDX, R10 and R8. RAX then has the result, and all other registers
 * stay as they were. */
#pragma once
#include "traps.h"

static inline i64 call_nucleus(u64 number, u64 a, u64 b, u64 c, u64 d, u64 e) {
    i64 result = (i64)number;
    register u64 r10 __asm__("r10") = d;
    register u64 r8 __asm__("r8") = e;
    __asm__ volatile("int $0x80"
                     : "+a"(result)
                     : "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8)
                     : "memory");
    return result;
}

static inline u64 call_number(const struct trap *t) { return t->rax; }
static inline u64 call_value(const struct trap *t, int i) {
    const u64 v[] = { t->rdi, t->rsi, t->rdx, t->r10, t->r8 };
    return v[i];
}
static inline void call_answer(struct trap *t, i64 result) {
    t->rax = (u64)result;
}
