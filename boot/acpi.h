/* acpi.h — which processors the machine has and where its PCI devices are, from
 * the tables that the firmware leaves in memory for every operating system
 * (ACPI specification 6.5). */
#pragma once
#include "../lib/base/base.h"

/* The table with this name, or 0: there is none, or it is damaged. */
const u8 *acpi_table(u64 root, const char *name);
enum { ACPI_HEADER = 36 }; /* what every table begins with */
/* Nothing in a table is aligned, so numbers are copied out. */
u64 acpi_number(const u8 *at, size_t bytes);

/* Writes the numbers of all usable processors into list, first before all
 * others, and returns how many there are. root is the physical address of the
 * first table. Without readable tables, first is the only one. */
u32 acpi_processors(u64 root, u32 first, u32 *list, u32 room);

/* The physical address of the configuration registers of all PCI devices, or
 * 0: the tables do not say. */
u64 acpi_pci(u64 root);

/* The same for the IOMMU that is responsible for all devices that no other one
 * names. */
u64 acpi_iommu(u64 root);
