/* One-way observation. Only this kernel writes its report and the probe.
 * No call into the nucleus, no common stack and no shared output lock. */
#include "look.h"
#include "symbols.h"
#include "../../arch/aarch64/partition.h"
#include "../../arch/aarch64/traps.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../lib/kernel/start.h"

const char kernel_name[] = "monitor";
u8 emergency[16384] __attribute__((aligned(PAGE)));
struct trap saved;
static struct probe *const probe = (void *)(DIRECT + PRIVATE);
static volatile u32 *uart;
static char transcript[4096];

void serial_write(const char *s, size_t n) {
    if (!uart) return;
    while (n--) {
        while (uart[6] & (1u << 5)) {}
        uart[0] = (u8)*s++;
    }
}

_Noreturn void stop_here(void) {
    for (;;) __asm__ volatile("wfe");
}

void exception(struct trap *f) {
    log("monitor: own fault at 0x%llx\n", f->pc);
    stop_here();
}

__attribute__((noinline)) static u32 question(void) {
    while (uart[6] & (1u << 4)) __asm__ volatile("yield");
    return uart[0] & 255;
}

static void capture(u64 root) {
    u64 n, written;
    struct event e;
    if (!copy_from(root, N_the_events, &n, 8) || !n ||
        !copy_from(root, N_the_events + 8 + ((n - 1) % EVENTS) * sizeof e,
                   &e, sizeof e) || event_number(&e) != n || e.processor)
        refuse("invalid final event");
    if (!copy_from(root, N_the_log, &written, 8) ||
        !written || written > sizeof transcript ||
        !copy_from(root, N_the_log + 8, transcript, written))
        refuse("incomplete nucleus log");

    log("monitor: events=%llu last=%u log=%llu crc=%08x\n",
        n, e.kind, written, crc32(transcript, written));
    if (e.kind == EVENT_TRAP) {
        u32 word;
        if (!copy_from(root, N_last_trap, &saved, sizeof saved) ||
            saved.cpu || saved.vector != 4 || saved.pc != e.a ||
            ((saved.esr >> 26) & 63) != e.b ||
            !copy_from(root, saved.pc, &word, sizeof word))
            refuse("exception and event disagree");
        log("monitor: fault pc=0x%llx sp=0x%llx esr=0x%llx far=0x%llx\n",
            saved.pc, saved.sp, saved.esr, saved.far);
        log("monitor: instruction=0x%08x\n", word);
    } else if (e.kind == EVENT_TRIAL && e.a == N_trial_hang) {
        log("monitor: last trial is hang\n");
    } else if (e.kind == EVENT_END) {
        log("monitor: observed end of run\n");
    } else refuse("unknown terminal event");
}

_Noreturn void monitor_main(u64 record) {
    const struct peer_record *r = (const void *)(DIRECT + record);
    u64 high, low, tcr;
    __asm__ volatile("mrs %0,ttbr1_el1; mrs %1,ttbr0_el1; mrs %2,tcr_el1"
                     : "=r"(high), "=r"(low), "=r"(tcr));
    if (low || !(tcr & 128) || high != r->boot.tables || high == r->root ||
        r->affinity != affinity() || probe->mark != MARK) stop_here();
    const u64 *done = inspect_page(r->root, N_terminal);
    if (!done) stop_here();
    __atomic_store_n(&probe->ready, ticks(), __ATOMIC_RELEASE);
    u64 limit = ticks() + r->boot.ticks_per_ms * 10000;
    while (!__atomic_load_n(done, __ATOMIC_ACQUIRE))
        if (ticks() >= limit) stop_here();

    /* The writer has finished using PL011. Turn on the receiver too. */
    uart = (volatile u32 *)(DIRECT + r->boot.serial_port);
    uart[12] |= 1u << 9;
    kernel_start(record);
    log("monitor: affinity=0x%llx root=0x%llx observing=0x%llx\n",
        affinity(), high, r->root);
    capture(r->root);
    log("monitor: ready\n");
    for (;;) {
        u32 token = question();
        if (token < 'A' || token > 'Z') continue;
        if (probe->mark != MARK) refuse("private word changed");
        log("monitor: reply %llu %c pc=0x%llx mark=0x%llx\n",
            ++probe->replies, token, saved.pc, probe->mark);
    }
}
