/* iommu.h — which memory a device can reach. The unit (Intel calls it VT-d)
 * stands between the devices and the memory and translates every address with
 * tables of the device. A device without tables reaches nothing.
 *
 * A device gets each page at the address at which its driver sees it. So the
 * driver can give its own pointers to the device. */
#pragma once
#include "../../boot/bootinfo.h"

/* registers: of the unit, as the nucleus sees them. A nucleus before us may
 * have left it on. The devices of all programs have to be quiet now. 0, or why
 * there is none. */
const char *iommu_start(volatile u8 *registers);
/* This device reaches everything, as without a unit: the monitor drives it.
 * After iommu_start and before iommu_on. 0: that is not possible. */
int iommu_let_pass(u16 device);
/* A device causes an interrupt by writing 4 bytes to an address from FEE00000
 * on. Its tables do not count there. So there is another table, with a line for
 * each interrupt that is allowed, and the unit refuses all others. Line n
 * belongs to this device from now on and causes this trap on this processor. 0:
 * the unit has not said that it knows. */
enum { LINES = 256 };
int interrupt_allow(u32 n, u16 device, u32 trap, u32 processor);
/* When this returns 1, no interrupt of this line is on its way any more. */
int interrupt_forbid(u32 n);
/* What a device has to write to for line n. The bytes are 0. */
static inline u32 interrupt_address(u32 n) {
    enum { BY_TABLE = 1 << 4, WITH_BYTES = 1 << 3 };
    return 0xfee00000 | n << 5 | BY_TABLE | WITH_BYTES;
}

/* From here on it translates, and looks at interrupts. */
const char *iommu_on(void);
int iommu_works(void);

/* The tables of the device with this number (bus, device and function). */
struct domain {
    u16 device, number; /* of the domain: from 1 on, for each a different one */
    u64 top; /* physical address of the first table, 0: none */
};
int domain_start(struct domain *d, u16 device, u16 number);
/* below 512 GiB. 0: no memory for the tables */
int domain_add(struct domain *d, u64 address, u64 frame);
enum { DOMAIN_BITS = 39 };
/* Takes everything away. When this returns 1, no access of the device is on its
 * way any more, and its pages can be given to others. 0: the unit has not said
 * so. Then they must never be used again. */
int domain_end(struct domain *d);

/* What a device has tried since the last call and was not allowed. */
struct refused {
    u16 device;
    int interrupt; /* it was one. Then there is no address */
    u32 reason;    /* tables 13 and 27 of the specification */
    u64 address;
};
int iommu_refused(struct refused *r);
