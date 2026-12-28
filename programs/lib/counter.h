/* counter.h — what a counter and those who ask it say to each other. The nucleus
 * sees only bytes. */
#pragma once
#include "../../lib/base/base.h"

struct counter_question {
    enum {
        ADD,
        HAND_OVER,   /* say the count, and end */
        FAIL_BEFORE, /* for tests: fail before adding */
        FAIL_AFTER   /* or after it, but before the answer */
    } what;
    u32 unused;
    i64 number;
};
struct counter_answer {
    i64 count;
    u64 version;
};
/* The argument of a counter is its version. This one adds one too much, now and
 * then. */
enum { COUNTER_WRONG = 9 };
