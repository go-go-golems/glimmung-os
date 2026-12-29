/* device.h — read and write the registers of a device: device_read() and
 * device_write() for 32 bits, and those with 16 and 64 behind the name.
 *
 * What was written to memory before is there when the device hears of a write, and
 * what is read from memory afterwards is not older than what was read from the
 * device. So a driver can write an order and ring a bell, and needs no barrier of
 * its own. */
#pragma once
#if defined(__x86_64__)
#include "x86_64/device.h"
#elif defined(__aarch64__)
#include "aarch64/device.h"
#else
#error "there is no arch/ folder for this processor"
#endif
