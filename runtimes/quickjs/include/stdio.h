/* stdio.h — text into memory (library.c). The others belong to the engine's
 * reports for its own developers. Nothing calls those, the linker leaves them
 * out, and we have no such functions. */
#pragma once
#include <stdarg.h>
#include <stddef.h>
int snprintf(char *, size_t, const char *, ...);
int vsnprintf(char *, size_t, const char *, va_list);

typedef struct nothing FILE;
extern FILE *stdout;
int printf(const char *, ...);
int fprintf(FILE *, const char *, ...);
int fputc(int, FILE *);
int putchar(int);
size_t fwrite(const void *, size_t, size_t, FILE *);
