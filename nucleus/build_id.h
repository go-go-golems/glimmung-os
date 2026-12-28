/* build_id.h — the linker computes a hash over the finished kernel and stores
 * it inside. Two kernels with the same number are the same kernel. */
#pragma once
#include "../lib/base/base.h"

enum { BUILD_ID = 20 };

const u8 *build_id(void);
/* its first 8 bytes as 16 hexadecimal digits, for people */
const char *build_name(void);
