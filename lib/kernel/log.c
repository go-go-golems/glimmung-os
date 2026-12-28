/* log.c — see log.h */
#include "log.h"
#if defined(__aarch64__)
#include "../../arch/aarch64/arm.h"
#else
#include "../../arch/x86_64/serial.h"
#endif

struct log the_log;

void log_text(const char *text, size_t n) {
    for (size_t i = 0; i < n; i++)
        the_log.text[(the_log.written + i) % sizeof the_log.text] = text[i];
    __atomic_store_n(&the_log.written, the_log.written + n, __ATOMIC_RELEASE);
    serial_write(text, n);
}

void log(const char *format, ...) {
    char line[256];
    struct text t = { line, sizeof line, 0 };
    va_list args;
    va_start(args, format);
    put_list(&t, format, args);
    va_end(args);
    log_text(line, t.length);
}
