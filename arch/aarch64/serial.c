/* serial.c — see serial.h. The registers are from Arm's "PrimeCell UART (PL011)
 * Technical Reference Manual", chapter 3. */
#include "serial.h"
#include "../../boot/bootinfo.h"
#include "cpu.h"
#include "device.h"

enum { DATA = 0, FLAGS = 0x18 / 4, LINE = 0x2c / 4, CONTROL = 0x30 / 4 };
enum { FULL = 1 << 5 };                        /* in FLAGS */
enum { ON = 1, SENDS = 1 << 8, HEARS = 1 << 9, ALL = ON | SENDS | HEARS };

static volatile u32 *port;

void serial_start(u32 first) {
    port = first ? (volatile u32 *)(DIRECT + first) : 0;
    /* Another kernel may be using it. Then a restart would lose its last bytes. */
    if (!port || (device_read(&port[CONTROL]) & ALL) == ALL) return;
    device_write(&port[CONTROL], 0);
    device_write(&port[LINE], 3 << 5); /* 8 bits */
    device_write(&port[CONTROL], ALL);
}

void serial_write(const char *s, size_t n) {
    if (!port) return;
    for (size_t i = 0; i < n; i++) {
        /* a port that never becomes ready must not stop a kernel */
        for (int tries = 0; device_read(&port[FLAGS]) & FULL && tries < 1000000; tries++)
            relax();
        device_write(&port[DATA], (u8)s[i]);
    }
}
