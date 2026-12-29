/* device.h — see ../device.h. The processor keeps this order by itself. The empty
 * instruction tells the compiler to keep it as well. */
#pragma once
#include "../../lib/base/base.h"

#define KEEP_ORDER() __asm__ volatile("" ::: "memory")
static inline u32 device_read(const volatile void *at) {
    u32 v = *(const volatile u32 *)at;
    KEEP_ORDER();
    return v;
}
static inline u64 device_read64(const volatile void *at) {
    u64 v = *(const volatile u64 *)at;
    KEEP_ORDER();
    return v;
}
static inline void device_write(volatile void *at, u32 v) {
    KEEP_ORDER();
    *(volatile u32 *)at = v;
}
static inline void device_write16(volatile void *at, u16 v) {
    KEEP_ORDER();
    *(volatile u16 *)at = v;
}
static inline void device_write64(volatile void *at, u64 v) {
    KEEP_ORDER();
    *(volatile u64 *)at = v;
}
