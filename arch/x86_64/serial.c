/* serial.c — a 16550 serial port at its traditional address. */
#include "serial.h"
#include "cpu.h"

enum {
    PORT = 0x3f8,
    DATA = PORT,
    DIVISOR_LOW = PORT, /* while LINE has its top bit set */
    DIVISOR_HIGH = PORT + 1,
    INTERRUPTS = PORT + 1,
    FIFO = PORT + 2,
    LINE = PORT + 3,
    MODEM = PORT + 4,
    STATUS = PORT + 5,
    SCRATCH = PORT + 7,
    READY = 0x20 /* in STATUS: the next byte may be written */
};

static int present;

void serial_start(void) {
    /* a register that does nothing: it keeps a value only if it exists */
    out8(SCRATCH, 0x5a);
    present = in8(SCRATCH) == 0x5a;
    if (!present) return;
    out8(INTERRUPTS, 0);
    out8(LINE, 0x80);
    out8(DIVISOR_LOW, 1); /* 115200 bits a second */
    out8(DIVISOR_HIGH, 0);
    out8(LINE, 3); /* 8 bits, no parity, 1 stop bit */
    out8(FIFO, 7);
    out8(MODEM, 3);
}

void serial_write(const char *s, size_t n) {
    if (!present) return;
    for (size_t i = 0; i < n; i++) {
        /* a port that never becomes ready must not stop a kernel */
        for (int tries = 0; !(in8(STATUS) & READY) && tries < 100000; tries++)
            relax();
        out8(DATA, (u8)s[i]);
    }
}
