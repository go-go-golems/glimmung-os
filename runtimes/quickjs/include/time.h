/* time.h — dates are UTC here, so localtime_r() has a difference of 0. */
#pragma once
typedef long time_t;
struct tm {
    long tm_gmtoff;
};
static inline struct tm *localtime_r(const time_t *t, struct tm *r) {
    (void)t;
    *r = (struct tm){ 0 };
    return r;
}
struct timespec {
    time_t tv_sec;
    long tv_nsec;
};
