/* pci.h — find a device on the PCI bus and make its registers readable.
 *
 * Every PCI device has 4096 bytes of configuration registers in memory, and
 * they say what it is and where its other registers are. There is an older way
 * to them, through two I/O ports: first write the address, then read the data.
 * Two kernels that do this at the same time would mix up their addresses, so we
 * do not use it. */
#pragma once
#include "../boot/image.h"

struct pci_device {
    struct kept_device place;
    volatile u8 *configuration;
};

/* The kinds of devices are numbers from the PCI specification. */
enum { PCI_USB_CONTROLLER = 0x0c0330 };

/* The first device of this kind on the first bus. 0: there is none, or the
 * firmware has not said where to look. Memory for page tables comes from r. */
int pci_find(const struct boot_info *boot, struct region *r, u32 kind,
             struct pci_device *found);
/* Lets the device read and write memory by itself, and returns its first bytes
 * bytes of registers, or 0: there is no memory for page tables. */
volatile u8 *pci_registers(const struct boot_info *boot, struct region *r,
                           const struct pci_device *device, u64 bytes);
