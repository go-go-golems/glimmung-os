/* device.h — the devices at the USB controller, and requests to one of them.
 *
 * Every USB device has an endpoint 0 that answers questions about what it is.
 * We ask each device in turn, and go through hubs to those behind them. */
#pragma once
#include "xhci.h"

struct device {
    u32 slot;
    u32 speed; /* 1: 12 Mbit/s, 2: 1.5, 3: 480, 4 and more: 5000 and more */
    u32 packet; /* bytes in a packet of endpoint 0 */

    /* The way to it: a socket of the machine, and then for each hub on the way
     * the number of its socket, 4 bits each, the first hub lowest. */
    u32 port, route, depth;
    /* A hub for 480 Mbit/s has a part that translates for slower devices. The
     * controller wants to know which hub that is. */
    u32 translator_slot, translator_port;

    /* input: what we want the controller to know about it. output: what the
     * controller says. Each is a list of descriptions (section 6.2). */
    u8 *input, *output;
    struct ring control; /* the orders for endpoint 0 */
    u8 description[18];  /* what it says about itself (USB 2.0, table 9-8) */
    int usable;          /* it answers, and is no hub */
    u8 *data;            /* a page: what the last request has brought */
};

/* A request to the device, as USB 2.0, section 9.3 describes it. If bit 7 of
 * type is set, the answer is in d->data. How many bytes came, or -1. */
int device_ask(struct device *d, u8 type, u8 request, u16 value, u16 index,
               u16 bytes);
enum { GET_DESCRIPTOR = 6, SET_CONFIGURATION = 9, SET_INTERFACE = 11 };
enum { DEVICE_DESCRIPTION = 1, CONFIGURATION, TEXT };

/* Opens an endpoint. address is as in its description: bit 7 is set if data
 * comes from the device. burst packets more than one may follow each other
 * without a pause. Only for "bulk" endpoints. 0: it did not work. */
int device_open(struct device *d, u8 address, u32 packet, u32 burst,
                struct ring *r);
/* the number under which the controller knows this endpoint */
static inline u32 endpoint_number(u8 address) {
    return 2 * (address & 15u) + (address >> 7);
}

/* Let an endpoint work again that the device has stopped. All orders in its ring
 * are forgotten. 1 if it worked. */
int device_clear(struct device *d, u8 address, struct ring *r);

/* Makes a list of all devices, also of those behind hubs. The controller has just
 * been started, and knows none. */
void devices_list(void);
/* The first one in the list for which wanted() says 1, or 0. */
struct device *device_find(int (*wanted)(struct device *d));
