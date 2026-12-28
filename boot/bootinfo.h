/* bootinfo.h — the boot record: what a kernel has to know at its first
 * instruction and cannot find out by itself. Whoever starts a kernel fills it
 * in. All addresses in it are physical, because the reader has not chosen its
 * page tables yet.
 *
 * A kernel uses what the record gives it and looks for nothing else. */
#pragma once
#include "../lib/base/base.h"

#define BOOT_MAGIC 0x544f4f424d494c47ull /* "GLIMBOOT" */
enum { BOOT_VERSION = 1 };

/* ---- how a kernel sees memory ----
 *
 * All of RAM appears once more, at DIRECT + its physical address. The kernel's
 * image is linked at IMAGE_BASE. Its stack ends at STACK_TOP, and the page
 * below the stack is not mapped, so that an overflow is noticed. */
#define DIRECT 0xffff800000000000ull
#define IMAGE_BASE 0xffffffff80000000ull
#define STACK_TOP 0xffffffffc0000000ull
enum { STACK_PAGES = 16 };

/* What the firmware said about a part of memory. The types are from the UEFI
 * specification 2.10, table 7.10. */
struct firmware_range {
    u32 type, unused;
    u64 start, virtual, pages, attributes;
};
enum {
    RANGE_LOADER_CODE = 1,
    RANGE_LOADER_DATA,
    RANGE_BOOT_CODE,
    RANGE_BOOT_DATA,
    RANGE_RUNTIME_CODE, /* the firmware's functions that stay callable */
    RANGE_RUNTIME_DATA,
    RANGE_FREE,
    RANGE_ACPI_TABLES = 9,
    RANGE_ACPI_KEPT = 10
};

/* 1 if it is memory: not registers of a device and not a hole */
static inline int is_memory(u32 type) {
    return (type >= RANGE_LOADER_CODE && type <= RANGE_FREE) ||
           type == RANGE_ACPI_TABLES || type == RANGE_ACPI_KEPT;
}

/* 1 if the firmware does not need it any more. The loader's own memory is in
 * here as well, with everything it has put there for the kernel. */
static inline int is_free_after_boot(u32 type) {
    return (type >= RANGE_LOADER_CODE && type <= RANGE_BOOT_DATA) ||
           type == RANGE_FREE;
}

/* Entry i of the map. A firmware may append fields to each entry, so the
 * distance between two of them is a number in the boot record. */
static inline const struct firmware_range *range_at(const void *map, u64 stride,
                                                    u64 i) {
    return (const void *)((const u8 *)map + i * stride);
}

/* A part of memory that is already in use when the kernel begins. */
enum use {
    USE_NONE,
    USE_IMAGE,    /* the kernel's own code and data */
    USE_STACK,    /* its first stack */
    USE_TABLES,   /* its first page tables */
    USE_RECORD,   /* this record and what it points to */
    USE_BUNDLE,   /* files that were loaded together with the kernel */
    USE_KEPT_BACK /* somebody else's: neither read it nor map it */
};

struct used_range {
    u64 start, pages;
    u32 use, unused;
};

/* A PCI function that the kernel must leave alone. */
struct kept_device {
    u8 bus, device, function, unused;
};

struct boot_info {
    u64 magic;
    u32 version, size;

    /* how to identify this run */
    u64 boot_number;
    u32 crash_recovered; /* the run before this one left a crash record */
    u32 processor_count;

    /* memory: the firmware's map, each entry map_stride bytes long */
    u64 map, map_bytes, map_stride;
    struct used_range used[12];
    u32 used_count, kept_device_count;
    struct kept_device kept_devices[8];

    /* the local APIC numbers of the processors this kernel may use. The one
     * that executes its first instruction is the first of them. */
    u32 processors[64];

    /* Two sets of page tables. Both show the kernel what is described above.
     * The first instruction runs with firmware_tables, which also map the low
     * addresses to themselves, as the firmware's functions need it. The kernel
     * then changes to tables, where low addresses are not mapped at all. */
    u64 tables, firmware_tables;
    u64 firmware_services; /* EFI_RUNTIME_SERVICES, or 0: there are none */
    u64 acpi_root;

    u64 ticks_per_ms; /* of the processor's time stamp counter */
    u64 loader_started, loader_finished;

    /* glimmung.cfg as text, and the file bundle */
    u64 settings, settings_bytes;
    u64 bundle, bundle_bytes;
};

/* The kernel's first instruction runs with interrupts off, in 64-bit mode, on
 * the stack below STACK_TOP, with the record's physical address in RDI. */
