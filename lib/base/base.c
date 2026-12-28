/* base.c — see base.h. It is compiled into the loader, into each kernel and
 * into the tests on the workstation. */
#include "base.h"

/* x86 has an instruction for each of these two, and moves many bytes
 * at once with it. */
void *memset(void *to, int byte, size_t n) {
#if defined(__aarch64__)
    u8 *t = to;
    for (size_t i = 0; i < n; i++) t[i] = (u8)byte;
#else
    void *t = to;
    __asm__ volatile("rep stosb" : "+D"(t), "+c"(n) : "a"(byte) : "memory");
#endif
    return to;
}

void *memcpy(void *to, const void *from, size_t n) {
#if defined(__aarch64__)
    u8 *t = to;
    const u8 *s = from;
    for (size_t i = 0; i < n; i++) t[i] = s[i];
#else
    void *t = to;
    __asm__ volatile("rep movsb" : "+D"(t), "+S"(from), "+c"(n)::"memory");
#endif
    return to;
}

int memcmp(const void *a, const void *b, size_t n) {
    const u8 *x = a, *y = b;
    for (; n--; x++, y++)
        if (*x != *y) return *x - *y;
    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

int same_text(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

u32 crc32(const void *data, size_t n) {
    const u8 *d = data;
    u32 c = ~0u;
    while (n--) {
        c ^= *d++;
        for (int i = 0; i < 8; i++) c = c & 1 ? c >> 1 ^ 0xedb88320u : c >> 1;
    }
    return ~c;
}

static void put_char(struct text *t, char c) {
    if (t->length + 1 >= t->room) return;
    t->at[t->length++] = c;
    t->at[t->length] = 0;
}

static void put_padded(struct text *t, const char *s, size_t n, size_t width,
                       int left, char fill) {
    if (!left)
        for (size_t i = n; i < width; i++) put_char(t, fill);
    for (size_t i = 0; i < n; i++) put_char(t, s[i]);
    if (left)
        for (size_t i = n; i < width; i++) put_char(t, ' ');
}

void put_list(struct text *t, const char *f, va_list args) {
    for (; *f; f++) {
        if (*f != '%') {
            put_char(t, *f);
            continue;
        }
        int left = 0, wide = 0;
        char fill = ' ', digits[24];
        size_t width = 0;
        f++;
        if (*f == '-') left = 1, f++;
        if (*f == '0') fill = '0', f++;
        while (*f >= '0' && *f <= '9')
            width = width * 10 + (size_t)(*f++ - '0');
        while (*f == 'l') wide = 1, f++;
        if (*f == 's') {
            const char *s = va_arg(args, const char *);
            put_padded(t, s, strlen(s), width, left, ' ');
            continue;
        }
        if (*f == 'c') {
            put_char(t, (char)va_arg(args, int));
            continue;
        }
        if (*f != 'd' && *f != 'u' && *f != 'x') {
            put_char(t, *f);
            continue;
        }
        u64 n;
        int negative = 0;
        if (*f == 'd') {
            i64 v = wide ? va_arg(args, i64) : va_arg(args, int);
            negative = v < 0;
            n = negative ? 0 - (u64)v : (u64)v;
        } else
            n = wide ? va_arg(args, u64) : va_arg(args, u32);
        u32 base = *f == 'x' ? 16 : 10;
        size_t at = sizeof digits;
        do digits[--at] = "0123456789abcdef"[n % base];
        while (n /= base);
        if (negative) digits[--at] = '-';
        put_padded(t, digits + at, sizeof digits - at, width, left, fill);
    }
}

void put(struct text *t, const char *format, ...) {
    va_list args;
    va_start(args, format);
    put_list(t, format, args);
    va_end(args);
}

int setting(const char *lines, const char *key, char *value, size_t room) {
    size_t k = strlen(key);
    for (const char *line = lines; *line;) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        if ((size_t)(end - line) > k && !memcmp(line, key, k) &&
            line[k] == '=') {
            size_t n = (size_t)(end - line) - k - 1;
            if (n && line[k + n] == '\r') n--;
            n = MIN(n, room - 1);
            memcpy(value, line + k + 1, n);
            value[n] = 0;
            return 1;
        }
        line = *end ? end + 1 : end;
    }
    return 0;
}
