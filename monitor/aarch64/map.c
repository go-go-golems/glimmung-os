/* Only the first block of external RAM is visible. That is where the
 * nucleus ELF, log, events, trap slots and translation pool all live. */
#include "../../boot/virt/partition.h"
#include "../../boot/virt/tables.h"

extern u8 __ro[], __rw[], __stack_bottom[], __stack_top[];
u64 prepare_monitor(u64 record);

#define BASE 0xffffffffa0000000ull
#define TOP  0xffffffffb0000000ull

u64 prepare_monitor(u64 record) {
    struct peer_record *r = (void *)record;
    if (record != PEER_RECORD || r->affinity != affinity()) return 0;
    low[0][1] = (u64)low[1] | 3;
    low[1][(PRIVATE - RAM) / BLOCK] = PRIVATE | NORMAL | RO | 1;
    *slot(DIRECT + RAM, 21) = RAM | NORMAL | RO | PXN | 1;
    *slot(DIRECT + PRIVATE, 12) = PRIVATE | NORMAL | PXN | 3;
    *slot(DIRECT + record, 12) = record | NORMAL | RO | PXN | 3;
    u64 uart = r->boot.serial_port;
    *slot(DIRECT + uart, 12) = uart | DEVICE | 3;
    for (u64 p = PEER_LOAD; p < (u64)__stack_bottom; p += PAGE) {
        u64 flags = p < (u64)__ro ? RO : p < (u64)__rw ? RO | PXN : PXN;
        *slot(BASE + p - PEER_LOAD, 12) = p | NORMAL | flags | 3;
    }
    for (u64 p = (u64)__stack_bottom; p < (u64)__stack_top; p += PAGE)
        *slot(TOP - ((u64)__stack_top - p), 12) = p | NORMAL | PXN | 3;
    r->boot.tables = (u64)tables;
    return record;
}
