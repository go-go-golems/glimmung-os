/* stdlib.h — memory.c has the first four, library.c the last one. */
#pragma once
#include <stddef.h>
void *malloc(size_t);
void *realloc(void *, size_t);
void free(void *);
size_t malloc_usable_size(void *);
_Noreturn void abort(void);

static inline int abs(int v) { return v < 0 ? -v : v; }
#define alloca __builtin_alloca
