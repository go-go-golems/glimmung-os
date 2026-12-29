/* stop.c — see stop.h. The order of the writes matters, because the reader is
 * another processor: first the registers, then the word that they are there. */
#include "stop.h"
#include "../../arch/cpu.h"
#include "../../arch/hold.h"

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
    if (!hold_ready()) return;
    if (!p) return;
    __atomic_store_n(&p->state, RUNNING, __ATOMIC_RELEASE);
    /* Somebody may want us already. A signal from before is lost, and whoever wants to
     * hold us has seen that we were not ready. So each of us writes first, and then
     * looks at what the other one has written. */
    everybody_sees();
    struct trap here = { 0 };
    trap_goes_to(&here, (u64)stop_ready, 0);
    if (__atomic_load_n(&the_stop.wanted, __ATOMIC_ACQUIRE)) stop_wait(&here);
}

void stop_wait(const struct trap *t) {
    struct processor *p = this_one();
    if (!p) return;
    p->registers = *t;
    __atomic_store_n(&p->state, STOPPED, __ATOMIC_RELEASE);
    for (u32 w; (w = __atomic_load_n(&the_stop.wanted, __ATOMIC_ACQUIRE)); relax())
        if (w == LEAVE) processor_leave();
    __atomic_store_n(&p->state, RUNNING, __ATOMIC_RELEASE);
}
