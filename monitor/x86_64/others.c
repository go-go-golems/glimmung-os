/* others.c — see ../others.h. A message called INIT stops another processor in any
 * state, so nobody has to be asked. */
#include "../../arch/x86_64/apic.h"
#include "../../arch/x86_64/launch.h"
#include "../../boot/symbols.h"
#include "../look.h"
#include "../others.h"

const char *others_ready(const struct boot_info *ours) {
    if (!apic_start()) return "this processor's APIC is too old";
    return used_for(ours, USE_START_CODE) ? 0
                                          : "the loader has left no room for it";
}

/* What it says about its own processors may be wrong. So all of them. */
const char *others_stop(const struct nucleus *n, const struct boot_info *ours) {
    const struct used_range *code = used_for(ours, USE_START_CODE);
    for (u32 i = 1; i < ours->processor_count; i++)
        if (!processor_park(ours->processors[i], code->start,
                            ours->firmware_tables, ours->ticks_per_ms))
            return "one of its processors cannot be stopped";
    return 0;
}

int other_start(const struct nucleus *n, const struct boot_info *ours, u64 record,
                u64 end) {
    const struct launch l = { .tables = n->boot->firmware_tables,
                              .stack = STACK_TOP,
                              .entry = n->image.entry,
                              .argument = record };
    return processor_launch(n->boot->processors[0],
                            used_for(ours, USE_START_CODE)->start, &l,
                            ours->ticks_per_ms);
}

/* What a processor reads when the interrupt arrives. If it does not find a
 * function there, that is a fault, for which it looks into the same table. At
 * the third one it resets the machine, and us with it. So we look before.
 *
 * Where the tables are is written in two registers of that processor, which
 * nobody else can read. We take the place that the nucleus's file says. */
int other_can_be_held(const struct nucleus *n, u32 i) {
    u64 entries = symbol_address(&n->image, "trap_entries"), code, stack;
    const struct gate good = trap_gate(TRAP_NMI, entries);
    struct gate gate;
    return nucleus_part(n, "idt", TRAP_NMI * sizeof gate, &gate, sizeof gate) &&
           !memcmp(&gate, &good, sizeof gate) &&
           nucleus_part(n, "gdt", i * 7 * sizeof code + KERNEL_CODE, &code,
                     sizeof code) &&
           (code | SEGMENT_USED) == (CODE_SEGMENT | SEGMENT_USED) &&
           nucleus_part(n, "tss",
                     i * sizeof(struct task_state) +
                         offsetof(struct task_state, own_stack[NMI_STACK - 1]),
                     &stack, sizeof stack) &&
           stack == symbol_address(&n->image, "stacks") +
                        (i * 3 + NMI_STACK) * OWN_STACK &&
           look_up(n->boot->tables, stack - 8) &&
           look_up(n->boot->tables, entries + TRAP_NMI * TRAP_ENTRY);
}
