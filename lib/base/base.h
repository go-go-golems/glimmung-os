/* base.h — the few things every kernel here needs and C does not bring along
 * when there is no operating system: number types, memory copies and text. */
#pragma once
#include <stdarg.h>
#include <stddef.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long i64;

_Static_assert(sizeof(u32) == 4 && sizeof(u64) == 8, "number sizes");

enum { PAGE = 4096 };
#define COUNT(a) (sizeof(a) / sizeof *(a))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ROUND_UP(n, to) (((n) + (to) - 1) / (to) * (to))

/* the compiler calls the first three by itself, even without a C library */
void *memset(void *to, int byte, size_t n);
void *memcpy(void *to, const void *from, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int same_text(const char *a, const char *b);

u32 crc32(const void *data, size_t n);

/* Text is written into a buffer of a fixed size. What does not fit is left
 * out, and the text always ends with a 0. */
struct text {
    char *at;
    size_t room, length;
};

/* Knows %s %c %d %u %x, %llu and %llx, a width, and a leading 0 or - for it.
 * The attribute lets the compiler check the arguments against the format. */
__attribute__((format(printf, 2, 3))) void put(struct text *t,
                                               const char *format, ...);
void put_list(struct text *t, const char *format, va_list args);

/* The value of "key=value" in lines of text, copied into value. 1 if found. */
int setting(const char *lines, const char *key, char *value, size_t room);
