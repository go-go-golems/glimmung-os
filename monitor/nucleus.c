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
                          const void *file, u64 bytes, const char *settings) {
    struct image image;
    const char *wrong = image_check(&image, file, bytes);
    if (wrong) return wrong;
    if (ours->processor_count < 2) return "there is only one processor";
    const struct used_range *room = used_for(ours, USE_NEXT_KERNEL),
                            *code = used_for(ours, USE_START_CODE);
    if (!room || !code) return "the loader has left no room for it";
    *n = (struct nucleus){ .image = image, .starts = n->starts };

    /* The nucleus that runs there now is about to lose its memory. All its
     * processors have to be out of it before. */
    for (u32 i = 1; n->starts && i < ours->processor_count; i++)
        if (!processor_park(ours->processors[i], code->start,
                            ours->firmware_tables, ours->ticks_per_ms))
            return "one of its processors cannot be stopped";

    struct region r = { room->start, room->start + room->pages * PAGE, DIRECT };
    struct boot_info draft = facts_for_it(ours);
    draft.start_number = ++n->starts;
    draft.settings = (u64)settings - DIRECT;
    draft.settings_bytes = strlen(settings);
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
    log("monitor: the nucleus begins on processor %u\n",
        n->boot->processors[0]);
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

int nucleus_has_crashed(struct nucleus *n) {
    if (n->crashed || !n->crash ||
        look(n->boot->tables, n->crash, &n->record, sizeof n->record) !=
            sizeof n->record ||
        !crash_is_whole(&n->record))
        return 0;
    n->crashed = 1;
    return 1;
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

/* waits until no processor is in this state any more, or 10 ms */
static void wait_while(const struct nucleus *n, u32 state) {
    u64 start = ticks();
    for (;;) {
        u32 still = 0;
        for (u32 i = 0; i < n->boot->processor_count; i++)
            still += state_of(n, i) == state;
        if (!still || ticks() - start > 10 * n->boot->ticks_per_ms) return;
        relax();
    }
}

/* What a processor reads when the interrupt arrives. If it does not find a
 * function there, that is a fault, for which it looks into the same table. At
 * the third one it resets the machine, and us with it. So we look before.
 *
 * Where the tables are is written in two registers of that processor, which
 * nobody else can read. We take the place that the nucleus's file says. */
static int read_part(const struct nucleus *n, const char *name, u64 offset,
                     void *to, u64 bytes) {
    u64 at = symbol_address(&n->image, name);
    return at && look(n->boot->tables, at + offset, to, bytes) == bytes;
}
static int can_be_interrupted(const struct nucleus *n) {
    u64 entries = symbol_address(&n->image, "trap_entries"), code, stack;
    const struct gate good = trap_gate(TRAP_NMI, entries);
    struct gate gate;
    return read_part(n, "idt", TRAP_NMI * sizeof gate, &gate, sizeof gate) &&
           !memcmp(&gate, &good, sizeof gate) &&
           read_part(n, "gdt", KERNEL_CODE, &code, sizeof code) &&
           (code | SEGMENT_USED) == (CODE_SEGMENT | SEGMENT_USED) &&
           read_part(n, "tss",
                     offsetof(struct task_state, own_stack[NMI_STACK - 1]),
                     &stack, sizeof stack) &&
           stack == symbol_address(&n->image, "stacks") +
                        NMI_STACK * OWN_STACK &&
           look_up(n->boot->tables, stack - 8) &&
           look_up(n->boot->tables, entries + TRAP_NMI * TRAP_ENTRY);
}

const char *nucleus_freeze(struct nucleus *n) {
    if (n->held) return 0;
    if (!n->stop) return "it has nothing called the_stop";
    if (!can_be_interrupted(n))
        return "its table of traps is damaged, and an interrupt would restart "
               "the machine. Another nucleus can still be started";
    if (!poke(n->boot->tables, n->stop, 1)) return "its memory is damaged";
    n->held = 1;
    /* A processor that is still in the firmware's waiting loop has a table of
     * traps that may be gone. An interrupt would restart the machine. */
    for (u32 i = 0; i < n->boot->processor_count; i++)
        if (state_of(n, i) == RUNNING) send_nmi(n->boot->processors[i]);
    wait_while(n, RUNNING);
    return 0;
}

void nucleus_continue(struct nucleus *n) {
    if (n->held && poke(n->boot->tables, n->stop, 0)) wait_while(n, STOPPED);
    n->held = 0;
}

u32 nucleus_processor(const struct nucleus *n, u32 i, struct processor *p) {
    u32 state = state_of(n, i);
    if (state == STOPPED && look(n->boot->tables, place_of(n, i), p,
                                 sizeof *p) != sizeof *p)
        return RUNNING;
    return state;
}

u32 nucleus_callers(const struct nucleus *n, const struct trap *t, u64 *list) {
    /* the chain of saved RBP registers, as in faults.c */
    u64 rbp = t->rbp, saved[2];
    u32 count = 0;
    while (count < CRASH_CALLERS && rbp &&
           look(n->boot->tables, rbp, saved, sizeof saved) == sizeof saved) {
        list[count++] = saved[1];
        if (saved[0] <= rbp) break;
        rbp = saved[0];
    }
    return count;
}
