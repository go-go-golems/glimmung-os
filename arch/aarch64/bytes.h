/* bytes.h — see ../bytes.h. Eight bytes at a time if both addresses allow it, and
 * no general register is wider than that. */
#pragma once
#include "../../lib/base/base.h"

static inline void fill_bytes(void *to, u8 byte, size_t n) {
    u8 *t = to;
    u64 eight = byte * 0x0101010101010101ull;
    for (; n && (u64)t % 8; n--) *t++ = byte;
    for (; n >= 8; n -= 8, t += 8) *(volatile u64 *)t = eight;
    while (n--) *(volatile u8 *)t++ = byte;
}
static inline void copy_bytes(void *to, const void *from, size_t n) {
    u8 *t = to;
    const u8 *f = from;
    if (((u64)t | (u64)f) % 8 == 0)
        for (; n >= 8; n -= 8, t += 8, f += 8)
            *(volatile u64 *)t = *(const u64 *)f;
    while (n--) *(volatile u8 *)t++ = *f++;
}
