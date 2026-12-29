#pragma once
#include "../../arch/aarch64/board.h"

/* Only inspect the linked objects in the first RAM block. */
const void *inspect_page(u64 root, u64 va);
int copy_from(u64 root, u64 va, void *to, u64 bytes);
