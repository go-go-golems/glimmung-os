/* library.c — the functions of the C library that the engine calls and that
 * lib/base/base.c does not have. From js/libc.c in devloop. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "../../programs/lib/program.h"
#include "js.h"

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
int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return (u8)*a - (u8)*b;
}
char *strchr(const char *s, int c) {
    for (;; s++) {
        if (*s == (char)c) return (char *)s;
        if (!*s) return 0;
    }
}
char *strrchr(const char *s, int c) {
    const char *found = 0;
    do
        if (*s == (char)c) found = s;
    while (*s++);
    return (char *)found;
}

/* The compiler calls this for BigInt: a division of 128 bits, bit by bit. */
unsigned __int128 __udivti3(unsigned __int128 a, unsigned __int128 b) {
    unsigned __int128 q = 0, r = 0;
    if (!(a >> 64) && !(b >> 64)) return (u64)a / (u64)b;
    for (int i = 127; i >= 0; i--) {
        /* the bit that a shift would lose: then r is larger than any b */
        int top = (int)(r >> 127);
        r = r << 1 | (a >> i & 1);
        if (top || r >= b) {
            r -= b;
            q |= (unsigned __int128)1 << i;
        }
    }
    return q;
}

/* ---- text ---- */
struct out {
    char *at;
    size_t room, length; /* length counts what has no room, too */
};
static void add(struct out *o, char c) {
    if (o->length + 1 < o->room) o->at[o->length] = c;
    o->length++;
}

/* The engine uses %s %c %d %u %x, l, a width, 0, + and a precision for %s, both
 * numbers also as *. put_list() of base.c does not say how much was missing. */
int vsnprintf(char *to, size_t room, const char *f, va_list args) {
    struct out o = { to, room, 0 };
    for (; *f; f++) {
        if (*f != '%') {
            add(&o, *f);
            continue;
        }
        char fill = ' ', digits[24], sign = 0;
        int plus = 0, width = 0, most = -1, wide = 0;
        for (f++; *f == '0' || *f == '+'; f++)
            if (*f == '0')
                fill = '0';
            else
                plus = 1;
        for (int *n = &width;; n = &most, *n = 0, f++) {
            if (*f == '*') *n = va_arg(args, int), f++;
            while (*f >= '0' && *f <= '9') *n = *n * 10 + *f++ - '0';
            if (*f != '.' || n == &most) break;
        }
        while (*f == 'l') wide = 1, f++;
        const char *s = digits;
        int n = 0;
        if (*f == 's') {
            s = va_arg(args, const char *);
            while (n != most && s[n]) n++;
        } else if (*f == 'c') {
            digits[n++] = (char)va_arg(args, int);
        } else if (*f == 'd' || *f == 'u' || *f == 'x') {
            u64 v = wide ? va_arg(args, u64) : va_arg(args, u32);
            if (*f == 'd') {
                i64 d = wide ? (i64)v : (int)v;
                sign = d < 0 ? '-' : plus ? '+' : 0;
                v = d < 0 ? 0 - (u64)d : (u64)d;
            }
            u32 base = *f == 'x' ? 16 : 10;
            char *p = digits + sizeof digits;
            do *--p = "0123456789abcdef"[v % base], n++;
            while (v /= base);
            s = p;
        } else {
            digits[n++] = *f;
            if (!*f) break;
        }
        if (sign) width--;
        if (sign && fill == '0') add(&o, sign);
        for (int i = n; i < width; i++) add(&o, fill);
        if (sign && fill != '0') add(&o, sign);
        for (int i = 0; i < n; i++) add(&o, s[i]);
    }
    if (room) to[MIN(o.length, room - 1)] = 0;
    return (int)o.length;
}
int snprintf(char *to, size_t room, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int n = vsnprintf(to, room, format, args);
    va_end(args);
    return n;
}

/* ---- the date, and the end ---- */
int gettimeofday(struct timeval *t, void *zone) {
    u64 us = (u64)(date_ms() * 1000);
    *t = (struct timeval){ (time_t)(us / 1000000), (long)(us % 1000000) };
    return 0;
}
_Noreturn void abort(void) {
    say("the engine has given up");
    end(-1);
}
_Noreturn void failed_check(const char *what, const char *file, int line) {
    say("%s:%d: the engine finds that this is wrong: %s", file, line, what);
    end(-1);
}
