/* symbols.h — the names in a kernel's file: which function or variable is at
 * which address. */
#pragma once
#include "image.h"

/* The address of a function or variable, or 0: the file has no such name. */
u64 symbol_address(const struct image *image, const char *name);
/* The name of the function or variable that this address belongs to, and how far
 * behind its beginning it is. 0: there is none. */
const char *symbol_at(const struct image *image, u64 address, u64 *offset);
