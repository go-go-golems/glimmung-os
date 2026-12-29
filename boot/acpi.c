/* acpi.c — see acpi.h.
 *
 * The first table names a list of tables, and the one that is called "APIC"
 * lists the processors. Nothing in them is aligned, so each number is copied
 * out. Every table is made so that the sum of its bytes is 0. */
#include "acpi.h"

u64 acpi_number(const u8 *at, size_t bytes) {
    u64 n = 0;
    memcpy(&n, at, bytes);
    return n;
}

static int adds_up(const u8 *table, u64 bytes) {
    u8 sum = 0;
    for (u64 i = 0; i < bytes; i++) sum += table[i];
    return bytes && !sum;
}

/* sections 5.2.5.3 and 5.2.8. The header of a table has 36 bytes: its name in
 * the first four, its length in the next four. */
enum { HEADER = 36 };
const u8 *acpi_table(u64 root, const char *name) {
    const u8 *pointer = (const void *)root;
    if (!root || memcmp(pointer, "RSD PTR ", 8) || !adds_up(pointer, 20))
        return 0;
    const u8 *list = (const void *)acpi_number(pointer + 24, 8);
    if (pointer[15] < 2 || !list || !adds_up(list, acpi_number(list + 4, 4)))
        return 0;
    for (u64 at = HEADER; at + 8 <= acpi_number(list + 4, 4); at += 8) {
        const u8 *table = (const void *)acpi_number(list + at, 8);
        if (!memcmp(table, name, 4) && adds_up(table, acpi_number(table + 4, 4)))
            return table;
    }
    return 0;
}

u32 acpi_processors(u64 root, u32 first, u32 *list, u32 room) {
    u32 n = 0;
    list[n++] = first;
    const u8 *t = acpi_table(root, "APIC");
    /* section 5.2.12: after 8 more bytes come entries of different kinds, each
     * beginning with its kind and its length */
    u64 end = t ? acpi_number(t + 4, 4) : 0;
    for (u64 at = HEADER + 8; at + 2 <= end && t[at + 1]; at += t[at + 1]) {
        const u8 *e = t + at;
        u32 processor, flags;
        if (e[0] == 0 && e[1] >= 8) { /* table 5.22 */
            processor = e[3];
            flags = (u32)acpi_number(e + 4, 4);
        } else if (e[0] == 9 && e[1] >= 16) { /* table 5.34 */
            processor = (u32)acpi_number(e + 4, 4);
            flags = (u32)acpi_number(e + 8, 4);
        } else
            continue;
        if (!(flags & 1)) continue; /* table 5.23: a place without one */
        int known = 0;
        for (u32 i = 0; i < n; i++) known |= list[i] == processor;
        if (!known && n < room) list[n++] = processor;
    }
    return n;
}

u64 acpi_iommu(u64 root) {
    const u8 *t = acpi_table(root, "DMAR");
    /* VT-d, section 8.1: after 12 more bytes come entries with a kind and a
     * length. Kind 0 is a unit, and bit 0 of its flags says "all others". */
    u64 end = t ? acpi_number(t + 4, 4) : 0, only = 0, units = 0;
    for (u64 at = HEADER + 12; at + 16 <= end && acpi_number(t + at + 2, 2);
         at += acpi_number(t + at + 2, 2)) {
        if (acpi_number(t + at, 2)) continue;
        only = acpi_number(t + at + 8, 8);
        units++;
        if (t[at + 4] & 1) return only;
    }
    /* A simulator lists the devices of its only unit one by one. */
    return units == 1 ? only : 0;
}

u64 acpi_pci(u64 root) {
    const u8 *t = acpi_table(root, "MCFG");
    /* After 8 more bytes come entries of 16 bytes: an address, a number for a
     * group of buses, and the first and last bus. We want group 0 from bus 0
     * on, which is all that small computers have. */
    u64 end = t ? acpi_number(t + 4, 4) : 0;
    for (u64 at = HEADER + 8; at + 16 <= end; at += 16)
        if (!acpi_number(t + at + 8, 2) && !t[at + 10]) return acpi_number(t + at, 8);
    return 0;
}
