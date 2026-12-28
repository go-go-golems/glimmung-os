/* stop.c — see stop.h. The order of the writes matters, because the reader is
 * another processor: first the registers, then the word that they are there. */
#include "stop.h"
#include "../../arch/x86_64/cpu.h"

struct stop the_stop;
static const struct boot_info *boot;

static struct processor *this_one(void) {
    u32 number = this_processor();
    for (u32 i = 0; i < boot->processor_count; i++)
        if (boot->processors[i] == number) return &the_stop.processors[i];
    return 0;
}

void stop_ready(const struct boot_info *b) {
    boot = b;
    struct processor *p = this_one();
    if (p) __atomic_store_n(&p->state, RUNNING, __ATOMIC_RELEASE);
}

void stop_wait(const struct trap *t) {
    struct processor *p = this_one();
    if (!p) return;
    p->registers = *t;
    __atomic_store_n(&p->state, STOPPED, __ATOMIC_RELEASE);
    while (__atomic_load_n(&the_stop.wanted, __ATOMIC_ACQUIRE)) relax();
    __atomic_store_n(&p->state, RUNNING, __ATOMIC_RELEASE);
}
