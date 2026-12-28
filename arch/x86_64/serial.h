/* serial.h — the first serial port, as a place for text. The laptop has none.
 * Then serial_start notices it, and writing does nothing. */
#pragma once
#include "../../lib/base/base.h"

void serial_start(void);
void serial_write(const char *s, size_t n);
