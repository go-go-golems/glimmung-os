/* events.c — the ring of events on the workstation. Four threads write into it
 * at the same time and as fast as they can, one reads. An event that is mixed
 * from two others would show, because b is computed from a. With a plain number
 * in place of the seal, 1908 of 12 million were mixed. */
#include "../monitor/history/ring.h"
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>

enum { WRITERS = 4, EACH = 3000000 };
static u64 mix(u64 a) { return (a ^ a >> 7) * 0x9e3779b97f4a7c15ull; }

static int running = WRITERS;
static void *write_events(void *who) {
    for (u64 i = 1; i <= EACH; i++) {
        u64 a = (u64)who << 32 | i;
        event(1 + a % (EVENT_KINDS - 1), a, mix(a));
        /* sometimes slowly, so that the reader gets something */
        if (i % 512 == 0)
            for (int k = 0; k < 20000; k++) __asm__ volatile("pause");
    }
    __atomic_fetch_sub(&running, 1, __ATOMIC_RELEASE);
    return 0;
}

static u64 copy(const void *from, u64 offset, void *to, u64 bytes) {
    memcpy(to, (const char *)from + offset, bytes);
    return bytes;
}

int main(void) {
    struct ring_reader r = { copy, &the_events, 0, 0 };
    static struct event got[1024];
    u64 count = 0, torn = 0, disorder = 0, last[WRITERS + 1] = { 0 },
        number = 0, pause = 1000000;
    pthread_t t[WRITERS];
    for (u64 i = 0; i < WRITERS; i++)
        pthread_create(&t[i], 0, write_events, (void *)(i + 1));
    for (int done = 0;;) {
        u64 n = ring_take(&r, got, 1024, done);
        for (u64 i = 0; i < n; i++) {
            const struct event *e = &got[i];
            u64 who = e->a >> 32;
            torn += e->b != mix(e->a) || who < 1 || who > WRITERS ||
                    e->kind != 1 + e->a % (EVENT_KINDS - 1);
            if (who > WRITERS) continue;
            /* each writer's own events keep their order */
            disorder += event_number(e) <= number || e->a <= last[who];
            number = event_number(e);
            last[who] = e->a;
        }
        count += n;
        /* A fast reader misses nothing, and we want to see that, too. */
        if (count >= pause) usleep(5000), pause += 1000000;
        if (done && !n && r.next == the_events.begun) break;
        done = !__atomic_load_n(&running, __ATOMIC_ACQUIRE);
    }
    for (int i = 0; i < WRITERS; i++) pthread_join(t[i], 0);
    printf("%llu read, %llu lost, %llu torn, %llu out of order\n", count,
           r.lost, torn, disorder);
    /* both have to happen, or the test has shown nothing */
    int good = count + r.lost == (u64)WRITERS * EACH && !torn && !disorder &&
               count > 100000 && r.lost > 1000;
    puts(good ? "ok" : "FAILED");
    return !good;
}
