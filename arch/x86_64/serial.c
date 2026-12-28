/* serial.c — a serial port of the kind 16550. */
#include "serial.h"
#include "cpu.h"

enum { /* its registers, counted from its first address */
    DATA = 0,
    DIVISOR_LOW = 0, /* while LINE has its top bit set */
    DIVISOR_HIGH = 1,
    INTERRUPTS = 1,
    FIFO = 2,
    LINE = 3,
    MODEM = 4,
    STATUS = 5,
    SCRATCH = 7,
    READY = 0x20 /* in STATUS: the next byte may be written */
};

static u16 port; /* 0: there is none */

void serial_start(u32 first) {
    port = (u16)first;
    if (!port) return;
    /* a register that does nothing: it keeps a value only if it exists */
    out8(port + SCRATCH, 0x5a);
    if (in8(port + SCRATCH) != 0x5a) {
        port = 0;
        return;
    }
    out8(port + INTERRUPTS, 0);
    out8(port + LINE, 0x80);
    out8(port + DIVISOR_LOW, 1); /* 115200 bits a second */
    out8(port + DIVISOR_HIGH, 0);
    out8(port + LINE, 3); /* 8 bits, no parity, 1 stop bit */
    out8(port + FIFO, 7);
    out8(port + MODEM, 3);
}

void serial_write(const char *s, size_t n) {
    if (!port) return;
    for (size_t i = 0; i < n; i++) {
        /* a port that never becomes ready must not stop a kernel */
        int tries = 0;
        while (!(in8(port + STATUS) & READY) && tries++ < 100000) relax();
        out8(port + DATA, (u8)s[i]);
    }
}
