/* serial.h — see ../serial.h. The kind is PL011. The port is the physical address
 * of its registers, which the first page tables show at DIRECT. */
#pragma once
#include "../../lib/base/base.h"

void serial_start(u32 port); /* or 0: use none */
void serial_write(const char *s, size_t n);
enum { SERIAL_USUAL = 0x09000000 }; /* in QEMU's machine "virt" */
