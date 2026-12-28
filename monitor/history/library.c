/* library.c — the functions of the C library that SQLite calls and that
 * lib/base/base.c does not have. */
#include "../../lib/base/base.h"

void *memmove(void *to, const void *from, size_t n) {
    u8 *t = to;
    const u8 *f = from;
    if (t <= f || t >= f + n) return memcpy(to, from, n);
    while (n--) t[n] = f[n];
    return to;
}

void *memchr(const void *in, int byte, size_t n) {
    const u8 *b = in;
    for (; n--; b++)
        if (*b == (u8)byte) return (void *)b;
    return 0;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (; n--; a++, b++)
        if (*a != *b || !*a) return (u8)*a - (u8)*b;
    return 0;
}
int strcmp(const char *a, const char *b) { return strncmp(a, b, ~0ull); }

char *strrchr(const char *s, int c) {
    const char *found = 0;
    do
        if (*s == (char)c) found = s;
    while (*s++);
    return (char *)found;
}
char *strchr(const char *s, int c) {
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (!*s) return 0;
    }
}

/* how many characters at the beginning are in the set, or are not */
static size_t span(const char *s, const char *set, int in) {
    size_t n = 0;
    while (s[n] && (strchr(set, s[n]) != 0) == in) n++;
    return n;
}
size_t strspn(const char *s, const char *set) { return span(s, set, 1); }
size_t strcspn(const char *s, const char *set) { return span(s, set, 0); }
