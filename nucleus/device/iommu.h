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
/* From here on it translates. */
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

/* A device has tried to reach something else since the last call: 1, and which
 * device and which address. */
int iommu_refused(u16 *device, u64 *address);
