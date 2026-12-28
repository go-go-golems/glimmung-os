/* serial.h — a serial port, as a place for text. The laptop has none. Then
 * serial_start notices it, and writing does nothing. */
#pragma once
#include "../../lib/base/base.h"

void serial_start(u32 port); /* its first address, or 0: use none */
void serial_write(const char *s, size_t n);
enum { SERIAL_USUAL = 0x3f8 };
