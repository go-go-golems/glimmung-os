/* log.h — lines of text about what a kernel does. They go to the serial
 * port, if there is one, and into memory, where they can be read later. */
#pragma once
#include "../base/base.h"

struct log {
    /* All bytes ever written; the newest are kept. It grows after the text is
     * there, so somebody else may read along. */
    u64 written;
    char text[1 << 16];
};
extern struct log the_log;

__attribute__((format(printf, 1, 2))) void log(const char *format, ...);
void log_text(const char *text, size_t n);
