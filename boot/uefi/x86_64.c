/* x86_64.c — see machine.h */
#include "machine.h"
#include "../../arch/x86_64/cpu.h"
#include "../acpi.h"

void machine_describe(struct boot_info *draft) {
    draft->serial_port = 0x3f8;
    draft->pci = acpi_pci(draft->acpi_root);
    draft->iommu = acpi_iommu(draft->acpi_root);
    draft->processor_count =
        acpi_processors(draft->acpi_root, this_processor(), draft->processors,
                        COUNT(draft->processors));
}

/* Another processor begins below 1 MiB (arch/x86_64/launch.h). */
void machine_reserve(struct boot_info *draft) {
    enum { LOW_END = 0xa0000 };
    use(draft, pages(START_PAGES, LOW_END), START_PAGES, USE_START_CODE);
}

_Noreturn void machine_enter(const struct boot_info *boot, u64 record, u64 entry,
                             u64 from, u64 to) {
    /* Bit 11 of this register allows page tables to say "do not run" (SDM volume
     * 3A, 2.2.1). */
    enum { EFER = 0xc0000080 };
    write_msr(EFER, read_msr(EFER) | 1 << 11);
    __asm__ volatile("cli\n\t"
                     "mov %0, %%cr3\n\t"
                     "mov %1, %%rsp\n\t"
                     "jmp *%2"
                     ::"r"(boot->firmware_tables), "r"(STACK_TOP), "r"(entry),
                     "D"(record)
                     : "memory");
    __builtin_unreachable();
}
