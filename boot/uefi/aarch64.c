/* aarch64.c — see machine.h. Numbers of sections are those of the ACPI
 * specification 6.5. */
#include "machine.h"
#include "../../arch/aarch64/board.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/processor.h"
#include "../acpi.h"

static struct board board_draft;

/* cpu.h promises this one. A kernel has its own (arch/aarch64/processor.c). */
_Noreturn void stop_here(void) {
    for (;;) __asm__ volatile("wfe");
}

static void show(struct boot_info *draft, u64 start, u64 bytes) {
    for (u32 i = 0; start && i < COUNT(draft->registers); i++) {
        if (draft->registers[i].pages) continue;
        u64 first = start / PAGE;
        draft->registers[i].start = first * PAGE;
        draft->registers[i].pages = (start + bytes + PAGE - 1) / PAGE - first;
        return;
    }
}

/* section 5.2.12: the interrupt controller and the processors */
static void read_madt(const u8 *t, struct board *b) {
    enum { GICC = 11, GICD = 12, GICR = 14, ITS = 15 };
    u32 ignored = 0;
    b->mpidr[b->cpus++] = affinity(); /* the one that runs this is the first */
    u64 end = acpi_number(t + 4, 4);
    for (u64 at = ACPI_HEADER + 8; at + 2 <= end && t[at + 1]; at += t[at + 1]) {
        const u8 *e = t + at;
        if (e[0] == GICD && e[1] >= 24) b->gicd = acpi_number(e + 8, 8);
        if (e[0] == ITS && e[1] >= 20 && !b->its) b->its = acpi_number(e + 8, 8);
        if (e[0] == GICR && e[1] >= 16 && !b->gicr) {
            b->gicr = acpi_number(e + 4, 8);
            b->redist_bytes = acpi_number(e + 12, 4);
        }
        if (e[0] != GICC || e[1] < 76 || !(acpi_number(e + 12, 4) & 1)) continue;
        u64 id = acpi_number(e + 68, 8);
        if (id == b->mpidr[0]) continue;
        if (b->cpus < PROCESSORS)
            b->mpidr[b->cpus++] = id;
        else
            ignored++;
    }
    if (ignored) say("loader: %u more processors are not used\n", ignored);
}

/* Arm's table IORT: how the numbers of devices pass from PCI to the SMMU and from
 * there to the ITS. Its entries are of different kinds, and each can have a list that
 * turns ranges of numbers into those of another entry. We accept only the case in
 * which nothing is turned: a device has the same number everywhere. 0: no unit that
 * we could use. */
static int same_numbers(const u8 *entry, u64 to) {
    u64 count = acpi_number(entry + 8, 4), at = acpi_number(entry + 12, 4);
    for (u64 i = 0; i < count; i++) {
        const u8 *m = entry + at + 20 * i;
        if (acpi_number(m, 4) == 0 && acpi_number(m + 4, 4) >= 255 &&
            acpi_number(m + 8, 4) == 0 && acpi_number(m + 12, 4) == to)
            return 1;
    }
    return 0;
}
static u64 find_smmu(const u8 *t) {
    enum { ITS_GROUP = 0, PCI_ROOT = 2, SMMU_3 = 4 };
    u64 count = acpi_number(t + 36, 4), its = 0, unit = 0, root = 0;
    u64 end = acpi_number(t + 4, 4);
    for (u64 i = 0, at = acpi_number(t + 40, 4); i < count && at + 40 <= end;
         i++, at += acpi_number(t + at + 1, 2)) {
        if (t[at] == ITS_GROUP) its = at;
        if (t[at] == SMMU_3) unit = at;
        if (t[at] == PCI_ROOT) root = at;
    }
    /* the devices see the caches of the processors */
    if (!its || !unit || !root || !(acpi_number(t + root + 16, 4) & 1)) return 0;
    return same_numbers(t + root, unit) && same_numbers(t + unit, its)
               ? acpi_number(t + unit + 16, 8)
               : 0;
}

void machine_describe(struct boot_info *draft) {
    struct board *b = &board_draft;
    u64 level, root = draft->acpi_root;
    __asm__ volatile("mrs %0, CurrentEL" : "=r"(level));
    if (level >> 2 != 1)
        give_up("the firmware has started us at level EL2, and we know only EL1");
    const u8 *madt = acpi_table(root, "APIC"), *gtdt = acpi_table(root, "GTDT"),
             *fadt = acpi_table(root, "FACP"), *spcr = acpi_table(root, "SPCR");
    if (!madt || !gtdt || !fadt)
        give_up("the firmware has no tables about the processors");
    read_madt(madt, b);
    if (!b->gicd || !b->gicr)
        give_up("the interrupt controller is not one that we know");
    b->ppi = (u32)acpi_number(gtdt + 64, 4); /* table 5.120: virtual, EL1 */
    u64 how = acpi_number(fadt + 129, 2);    /* section 5.2.9.4 */
    if (!(how & 1)) give_up("the firmware has no PSCI");
    b->hvc = (how & 2) != 0;
    /* Microsoft's table SPCR: 3 is a PL011, and 14 the part of it that every Arm
     * server has. The address is in the structure that begins at 40. */
    if (spcr && (spcr[36] == 3 || spcr[36] == 14)) {
        u64 port = acpi_number(spcr + 44, 8);
        if (port >> 32 == 0) draft->serial_port = (u32)port;
    }
    show(draft, draft->serial_port, PAGE);
    show(draft, b->gicd, 0x10000);
    show(draft, b->gicr, b->redist_bytes);
    show(draft, b->its, 0x10000);
    draft->pci = acpi_pci(root);
    const u8 *iort = acpi_table(root, "IORT");
    draft->iommu = iort ? find_smmu(iort) : 0;
    draft->processor_count = b->cpus;
    for (u32 i = 0; i < b->cpus; i++) draft->processors[i] = i;
    draft->board = (u64)b;
    draft->board_bytes = sizeof *b;
    say("loader: %u processors, GIC at %llx and %llx, timer %u, PSCI by %s\n",
        b->cpus, b->gicd, b->gicr, b->ppi, b->hvc ? "HVC" : "SMC");
    say("loader: PCI at %llx, SMMU at %llx, ITS at %llx\n", draft->pci,
        draft->iommu, b->its);
}

void machine_reserve(struct boot_info *draft) { (void)draft; }

/* what the caches have for this memory goes there, and they forget it */
static void clean(u64 from, u64 to) {
    u64 kind;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(kind));
    u64 line = 4ull << (kind >> 16 & 15);
    for (u64 at = from / line * line; at < to; at += line)
        __asm__ volatile("dc civac, %0" ::"r"(at) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

/* enter.S */
_Noreturn void enter_kernel(u64 low, u64 high, u64 control, u64 record,
                            u64 entry);
extern const u8 enter_end[];

_Noreturn void machine_enter(const struct boot_info *boot, u64 record, u64 entry,
                             u64 from, u64 to) {
    u64 low = boot->firmware_tables, high = boot->tables, sizes, most = 5;
    __asm__ volatile("msr daifset, #15; mrs %0, id_aa64mmfr0_el1" : "=r"(sizes));
    /* translation_control() of the kernel, which is not in this file */
    u64 control = 0xb5103510 | MIN(sizes & 15, most) << 32;
    clean((u64)enter_kernel, (u64)enter_end);
    clean(from, to);
    enter_kernel(low, high, control, record, entry);
}
