/* log.h — lines of text about what the nucleus does. They go to the serial
 * port, if there is one, and into memory, where they can be read later. */
#pragma once
#include "../lib/base/base.h"

struct log {
    u64 written; /* all bytes ever written; the newest are kept */
    char text[1 << 16];
};
extern struct log the_log;

__attribute__((format(printf, 1, 2))) void log(const char *format, ...);
void log_text(const char *text, size_t n);
