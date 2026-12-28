/* pthread.h — a process has one thread. So locks do nothing. Only Atomics.wait
 * would wait for another thread; the engine refuses that (JS_SetCanBlock), and
 * those functions never run. */
#pragma once
#include <stdlib.h>
#include <time.h>
typedef int pthread_mutex_t, pthread_cond_t, pthread_condattr_t;
#define PTHREAD_MUTEX_INITIALIZER 0
#define pthread_mutex_lock(m) ((void)(m))
#define pthread_mutex_unlock(m) ((void)(m))
#define pthread_condattr_init(how) ((void)(how))
#define pthread_condattr_setclock(how, clock) ((void)(how))
#define pthread_condattr_destroy(how) ((void)(how))
#define pthread_cond_init(c, how) ((void)(c))
#define pthread_cond_destroy(c) ((void)(c))
#define pthread_cond_signal(c) ((void)(c))
#define pthread_cond_wait(c, m) abort()
#define pthread_cond_timedwait(c, m, t) (abort(), 0)
#define CLOCK_MONOTONIC 1
#define clock_gettime(clock, t) (*(t) = (struct timespec){ 0 })
