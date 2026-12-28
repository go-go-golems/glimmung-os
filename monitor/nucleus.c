/* nucleus.c — see nucleus.h */
#include "nucleus.h"
#include "../arch/x86_64/apic.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/launch.h"
#include "../boot/symbols.h"
#include "../lib/kernel/log.h"
#include "look.h"

/* What the nucleus is told. It gets all processors but the first and all memory
 * but ours. It must not call the firmware, because we may be doing that at the
 * same time, and the serial port is ours. */
static struct boot_info facts_for_it(const struct boot_info *ours) {
    struct boot_info b = *ours;
    b.used_count = 0;
    for (u32 i = 0; i < ours->used_count; i++) {
        struct used_range u = ours->used[i];
        if (u.use == USE_NEXT_KERNEL) continue; /* it is inside of this one */
        if (u.use != USE_START_CODE) u.use = USE_KEPT_BACK;
        b.used[b.used_count++] = u;
    }
    b.processor_count = ours->processor_count - 1;
    for (u32 i = 0; i < b.processor_count; i++)
        b.processors[i] = ours->processors[i + 1];
    b.firmware_services = 0;
    b.serial_port = 0;
    b.bundle = b.bundle_bytes = 0;
    return b;
}

const char *nucleus_start(struct nucleus *n, const struct boot_info *ours,
                          const void *file, u64 bytes) {
    *n = (struct nucleus){ .starts = n->starts };
    if (ours->processor_count < 2) return "there is only one processor";
    const struct used_range *room = used_for(ours, USE_NEXT_KERNEL),
                            *code = used_for(ours, USE_START_CODE);
    if (!room || !code) return "the loader has left no room for it";
    const char *wrong = image_check(&n->image, file, bytes);
    if (wrong) return wrong;

    /* The nucleus that runs there now is about to lose its memory. All its
     * processors have to be out of it before. */
    for (u32 i = 1; n->starts && i < ours->processor_count; i++)
        if (!processor_park(ours->processors[i], code->start,
                            ours->firmware_tables, ours->ticks_per_ms))
            return "one of its processors cannot be stopped";

    struct region r = { room->start, room->start + room->pages * PAGE, DIRECT };
    struct boot_info draft = facts_for_it(ours);
    draft.start_number = ++n->starts;
    u64 record = place_kernel(&r, &n->image, &draft);
    if (!record) return "its room is too small";
    n->boot = (const void *)(DIRECT + record);
    n->log = symbol_address(&n->image, "the_log");
    n->crash = symbol_address(&n->image, "the_crash");
    n->stop = symbol_address(&n->image, "the_stop");
    const struct launch l = { .tables = n->boot->firmware_tables,
                              .stack = STACK_TOP,
                              .entry = n->image.entry,
                              .argument = record };
    if (!processor_launch(n->boot->processors[0], code->start, &l,
                          ours->ticks_per_ms))
        return "its first processor does not answer";
    return 0;
}

u64 nucleus_log(struct nucleus *n, char *to, u64 room) {
    enum { KEPT = sizeof the_log.text };
    u64 written;
    if (!n->log || look(n->boot->tables, n->log + offsetof(struct log, written),
                        &written, sizeof written) != sizeof written)
        return 0;
    if (written - n->log_read > KEPT) n->log_read = written - KEPT;
    u64 from = n->log_read % KEPT;
    u64 bytes = MIN(MIN(written - n->log_read, room), KEPT - from);
    u64 got = look(n->boot->tables, n->log + offsetof(struct log, text) + from,
                   to, bytes);
    n->log_read += got;
    return got;
}

int nucleus_crashed(const struct nucleus *n, struct crash *crash) {
    return n->crash && look(n->boot->tables, n->crash, crash, sizeof *crash) ==
                           sizeof *crash &&
           crash_is_whole(crash);
}

/* ---- holding it ---- */
static u64 place_of(const struct nucleus *n, u32 i) {
    return n->stop + offsetof(struct stop, processors) +
           i * sizeof(struct processor);
}

static u32 state_of(const struct nucleus *n, u32 i) {
    u32 state;
    if (!n->stop || look(n->boot->tables, place_of(n, i), &state,
                         sizeof state) != sizeof state)
        return NOT_OURS;
    return state;
}

/* waits until no processor is in this state any more; how many still are */
static u32 wait_while(const struct nucleus *n, u32 state) {
    u64 start = ticks();
    for (;;) {
        u32 still = 0;
        for (u32 i = 0; i < n->boot->processor_count; i++)
            still += state_of(n, i) == state;
        if (!still || ticks() - start > 10 * n->boot->ticks_per_ms)
            return still;
        relax();
    }
}

u32 nucleus_freeze(struct nucleus *n) {
    if (!n->stop || !poke(n->boot->tables, n->stop, 1)) return 0;
    /* A processor that is still in the firmware's waiting loop has a table of
     * traps that may be gone. An interrupt would restart the machine. */
    for (u32 i = 0; i < n->boot->processor_count; i++)
        if (state_of(n, i) == RUNNING) send_nmi(n->boot->processors[i]);
    return wait_while(n, RUNNING);
}

void nucleus_continue(struct nucleus *n) {
    if (n->stop && poke(n->boot->tables, n->stop, 0)) wait_while(n, STOPPED);
}

static void put_place(const struct nucleus *n, struct text *t, u64 address) {
    u64 offset;
    const char *name = symbol_at(&n->image, address, &offset);
    if (name)
        put(t, "%llx (%s + %llu)", address, name, offset);
    else
        put(t, "%llx (no function)", address);
}

void nucleus_describe(const struct nucleus *n, struct text *t) {
    u32 waiting = 0;
    for (u32 i = 0; i < n->boot->processor_count; i++) {
        u32 number = n->boot->processors[i], state = state_of(n, i);
        struct processor p;
        if (state == NOT_OURS) {
            waiting++;
            continue;
        }
        if (state != STOPPED || look(n->boot->tables, place_of(n, i), &p,
                                     sizeof p) != sizeof p) {
            put(t, "processor %u of the nucleus does not answer\n", number);
            continue;
        }
        put(t, "processor %u of the nucleus stands at ", number);
        put_place(n, t, p.registers.rip);
        put(t, "\nprocessor %u of the nucleus was called from", number);
        /* the chain of saved RBP registers, as in faults.c */
        u64 rbp = p.registers.rbp, saved[2];
        for (int depth = 0; depth < CRASH_CALLERS && rbp &&
                            look(n->boot->tables, rbp, saved, sizeof saved) ==
                                sizeof saved;
             depth++) {
            put(t, " ");
            put_place(n, t, saved[1]);
            if (saved[0] <= rbp) break;
            rbp = saved[0];
        }
        put(t, "\n");
    }
    if (waiting)
        put(t, "%u of its processors have not been started\n", waiting);
}
