/* nucleus.c — see nucleus.h */
#include "nucleus.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/launch.h"
#include "../boot/symbols.h"
#include "../lib/kernel/log.h"
#include "look.h"

/* What the nucleus is told. It gets all processors but the first and all memory
 * but ours. It must not call the firmware, because we may be doing that at the
 * same time, and the serial port is ours. */
static struct boot_info describe(const struct boot_info *ours) {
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
    *n = (struct nucleus){ 0 };
    if (ours->processor_count < 2) return "there is only one processor";
    const struct used_range *room = used_for(ours, USE_NEXT_KERNEL),
                            *code = used_for(ours, USE_START_CODE);
    if (!room || !code) return "the loader has left no room for it";
    const char *wrong = image_check(&n->image, file, bytes);
    if (wrong) return wrong;

    struct region r = { room->start, room->start + room->pages * PAGE, DIRECT };
    struct boot_info draft = describe(ours);
    u64 record = place_kernel(&r, &n->image, &draft);
    if (!record) return "its room is too small";
    n->boot = (const void *)(DIRECT + record);
    n->log = symbol_address(&n->image, "the_log");
    n->crash = symbol_address(&n->image, "the_crash");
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
