/* sys/time.h — the date. library.c has the function. */
#pragma once
#include <time.h>
struct timeval {
    time_t tv_sec;
    long tv_usec;
};
int gettimeofday(struct timeval *, void *);
