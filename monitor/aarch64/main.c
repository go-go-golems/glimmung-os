/* One-way observation. Only this kernel writes its report and the probe.
 * No call into the nucleus, no common stack and no shared output lock. */
#include "look.h"
#include "symbols.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/device.h"
#include "../../boot/virt/partition.h"
#include "../../lib/kernel/build_id.h"
#include "../../lib/kernel/events.h"
#include "../../lib/kernel/log.h"
#include "../../arch/serial.h"
#include "../../lib/kernel/start.h"

const char kernel_name[] = "monitor";
const u8 expected[BUILD_ID] = N_ID;
struct board board; /* it has one processor and hears no interrupts */
struct trap saved;
static struct probe *const probe = (void *)(DIRECT + PRIVATE);
static volatile u32 *uart; /* for reading; serial.c writes */
static char transcript[4096];

__attribute__((noinline)) static u32 question(void) {
    while (device_read(&uart[6]) & (1u << 4)) __asm__ volatile("yield");
    return device_read(&uart[0]) & 255;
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
            saved.cpu || saved.slot != 4 || saved.pc != e.a ||
            saved.vector != e.b ||
            !copy_from(root, saved.pc, &word, sizeof word))
            refuse("exception and event disagree");
        log("monitor: fault pc=0x%llx sp=0x%llx esr=0x%llx far=0x%llx\n",
            saved.pc, saved.sp, saved.esr, saved.far);
        log("monitor: instruction=0x%08x\n", word);
    } else if (e.kind == EVENT_END) {
        log("monitor: observed end of run\n");
    } else refuse("unknown terminal event");
}

_Noreturn void monitor_main(u64 record);
_Noreturn void monitor_main(u64 record) {
    const struct peer_record *r = (const void *)(DIRECT + record);
    u64 high, low, tcr;
    __asm__ volatile("mrs %0,ttbr1_el1; mrs %1,ttbr0_el1; mrs %2,tcr_el1"
                     : "=r"(high), "=r"(low), "=r"(tcr));
    if (low || !(tcr & 128) || high != r->boot.tables || high == r->root ||
        r->affinity != affinity() || probe->mark != MARK) stop_here();
    uart = (volatile u32 *)(DIRECT + r->boot.serial_port);
    /* Refuse a stale symbol layout before letting the bootstrap proceed. */
    u8 id[BUILD_ID];
    const u64 *done = inspect_page(r->root, N_terminal);
    if (!done || !copy_from(r->root, N_build_id_note + 16, id, sizeof id) ||
        memcmp(id, expected, sizeof id)) {
        serial_start(r->boot.serial_port);
        refuse("wrong nucleus build or map");
    }
    __atomic_store_n(&probe->ready, ticks(), __ATOMIC_RELEASE);
    to_memory(&probe->ready); /* the other processor has no caches yet */
    /* A crash publishes a complete snapshot. A hung writer may publish
     * nothing. A serial '?' still reaches this CPU in that case. */
    int complete;
    while (!(complete = __atomic_load_n(done, __ATOMIC_ACQUIRE))) {
        if (!(device_read(&uart[6]) & (1u << 4)) &&
            (device_read(&uart[0]) & 255) == '?')
            break;
        __asm__ volatile("yield");
    }
    kernel_start(record);
    log("monitor: affinity=0x%llx root=0x%llx observing=0x%llx\n",
        affinity(), high, r->root);
    if (complete) capture(r->root);
    else log("monitor: no terminal record, snapshot unavailable\n");
    log("monitor: ready\n");
    for (;;) {
        u32 token = question();
        if (token < 'A' || token > 'Z') continue;
        if (probe->mark != MARK) refuse("private word changed");
        log("monitor: reply %llu %c pc=0x%llx mark=0x%llx\n",
            ++probe->replies, token, saved.pc, probe->mark);
    }
}
