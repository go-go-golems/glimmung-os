/* log.c — see log.h */
#include "log.h"
#include "../arch/x86_64/serial.h"

struct log the_log;

void log(const char *format, ...) {
    char line[256];
    struct text t = { line, sizeof line, 0 };
    va_list args;
    va_start(args, format);
    put_list(&t, format, args);
    va_end(args);
    for (size_t i = 0; i < t.length; i++)
        the_log.text[the_log.written++ % sizeof the_log.text] = line[i];
    serial_write(line, t.length);
}
