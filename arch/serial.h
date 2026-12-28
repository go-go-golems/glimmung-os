/* serial.h — a serial port, as a place for text: serial_start(port) and
 * serial_write(). SERIAL_USUAL is the port to try if nobody has named one. */
#pragma once
#if defined(__x86_64__)
#include "x86_64/serial.h"
#elif defined(__aarch64__)
#include "aarch64/serial.h"
#else
#error "there is no arch/ folder for this processor"
#endif
