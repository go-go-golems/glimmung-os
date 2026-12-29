/* Like monitor/look.c, check each page before treating it as a pointer.
 * This observer only reads the nucleus ELF's linear high mapping. It
 * accepts no device, block, stack or arbitrary direct-map translations. */
#include "look.h"
#include "symbols.h"
#include "../../arch/aarch64/paging.h"

enum { TABLES = 11 }; /* boot/virt/tables.h */

const void *inspect_page(u64 root, u64 va) {
    u64 pool = LOAD + (N_tables - IMAGE_BASE);
    if (root != pool || va < IMAGE_BASE || va >= N_stack_bottom)
        return 0;
    u64 pa = root, seen = 0;
    for (int shift = 39; shift >= 12; shift -= 9) {
        u64 index = (pa - pool) / PAGE;
        if ((pa % PAGE) || index >= TABLES || (seen & (1ull << index)))
            return 0;
        seen |= 1ull << index;
        const u64 *table = (const u64 *)(DIRECT + pa);
        u64 e = table[(va >> shift) & 511];
        if ((e & 3) != 3) return 0;
        if (shift > 12) {
            pa = e & ENTRY_ADDRESS;
            continue;
        }
        pa = LOAD + (va - IMAGE_BASE);
        /* We read it through the caches, so the nucleus has to do that, too.
         * Otherwise each could see something different. */
        u64 kind = PTE_USED | PTE_SHARED | PTE_MEMORY;
        if ((e & ENTRY_ADDRESS) != (pa & ~4095ull) || (e & kind) != kind)
            return 0;
        return (const void *)(DIRECT + pa);
    }
    return 0;
}

int copy_from(u64 root, u64 va, void *to, u64 bytes) {
    if (va < IMAGE_BASE || va >= N_stack_bottom ||
        bytes > N_stack_bottom - va) return 0;
    while (bytes) {
        const void *p = inspect_page(root, va);
        if (!p) return 0;
        u64 n = MIN(bytes, PAGE - va % PAGE);
        memcpy(to, p, n);
        to = (u8 *)to + n;
        va += n;
        bytes -= n;
    }
    return 1;
}
