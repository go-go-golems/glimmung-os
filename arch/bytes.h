/* bytes.h — fill_bytes() and copy_bytes(), the insides of memset() and memcpy()
 * (lib/base/base.c). They also run before there are page tables, when some
 * processors refuse a number that does not lie at a multiple of its size. */
#pragma once
#if defined(__x86_64__)
#include "x86_64/bytes.h"
#elif defined(__aarch64__)
#include "aarch64/bytes.h"
#else
#error "there is no arch/ folder for this processor"
#endif
