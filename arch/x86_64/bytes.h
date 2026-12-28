/* bytes.h — see ../bytes.h. The processor has an instruction for each of them,
 * and moves many bytes at once with it. */
#pragma once
#include "../../lib/base/base.h"

static inline void fill_bytes(void *to, u8 byte, size_t n) {
    __asm__ volatile("rep stosb" : "+D"(to), "+c"(n) : "a"(byte) : "memory");
}
static inline void copy_bytes(void *to, const void *from, size_t n) {
    __asm__ volatile("rep movsb" : "+D"(to), "+S"(from), "+c"(n)::"memory");
}
