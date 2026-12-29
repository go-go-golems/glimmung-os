/* device.h — read and write the registers of a device.
 *
 * "volatile" is not enough here. The compiler may join such an access with the
 * calculation of its address (ldr w10, [x9, #12]!). If the device is imitated by a
 * hypervisor, the processor tells it which register is meant only for the plain
 * instructions. KVM answers the others with an error, which we see as a machine
 * check. Seen on a Cortex-X925, 28 December 2026, and never without KVM. */
#pragma once
#include "../../lib/base/base.h"

static inline u32 device_read(const volatile void *at) {
    u32 v;
    __asm__ volatile("ldr %w0, [%1]" : "=r"(v) : "r"(at) : "memory");
    return v;
}
static inline u64 device_read64(const volatile void *at) {
    u64 v;
    __asm__ volatile("ldr %0, [%1]" : "=r"(v) : "r"(at) : "memory");
    return v;
}
static inline void device_write(volatile void *at, u32 v) {
    __asm__ volatile("str %w0, [%1]" ::"r"(v), "r"(at) : "memory");
}
