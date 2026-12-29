/* pci.c — see pci.h */
#include "pci.h"
#include "../arch/device.h"
#include "../arch/paging.h"

/* where a field is in the configuration registers */
enum { MAKER = 0x00, COMMAND = 0x04, KIND = 0x08, HEADER = 0x0e, BASE = 0x10 };

static volatile u8 *show(const struct boot_info *boot, struct region *r,
                         u64 physical, u64 bytes) {
    if (!map(r, boot->tables, DIRECT + physical, physical, bytes,
             MAP_WRITE | MAP_NO_RUN | MAP_DEVICE))
        return 0;
    tables_changed();
    return (volatile u8 *)(DIRECT + physical);
}

static u32 read(const struct pci_device *d, u32 field) {
    return device_read(d->configuration + field);
}

int pci_find(const struct boot_info *boot, struct region *r, u32 kind,
             struct pci_device *found) {
    enum { DEVICES = 32, FUNCTIONS = 8 };
    volatile u8 *bus = boot->pci ? show(boot, r, boot->pci,
                                        DEVICES * FUNCTIONS * PAGE)
                                 : 0;
    if (!bus) return 0;
    for (u32 i = 0; i < DEVICES * FUNCTIONS; i++) {
        u32 device = i / FUNCTIONS, function = i % FUNCTIONS;
        *found = (struct pci_device){
            .place = { .device = (u8)device, .function = (u8)function },
            .configuration = bus + i * PAGE,
        };
        /* where nothing answers, all bits are 1 */
        if ((u16)read(found, MAKER) != 0xffff && read(found, KIND) >> 8 == kind)
            return 1;
        /* bit 7: the device has more functions than the first */
        if (!function && !(found->configuration[HEADER] & 0x80))
            i += FUNCTIONS - 1;
    }
    return 0;
}

volatile u8 *pci_registers(const struct boot_info *boot, struct region *r,
                           const struct pci_device *device, u64 bytes) {
    /* bit 1: answer to memory addresses, 2: use memory itself, 10: no
     * interrupts over the old lines */
    device_write16(device->configuration + COMMAND,
                   (u16)(read(device, COMMAND) | 1 << 1 | 1 << 2 | 1 << 10));
    u64 base = read(device, BASE);
    /* bits 1 and 2: the address has 64 bits */
    if ((base & 6) == 4) base |= (u64)read(device, BASE + 4) << 32;
    return show(boot, r, base & ~15ull, bytes);
}
