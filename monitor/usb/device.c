/* device.c — see device.h */
#include "device.h"

enum { MOST = 16, FAST = 4 /* speeds from here on are USB 3 */ };
static struct device devices[MOST];
static u32 count;

/* An endpoint that has stopped stands still until we say that we have
 * understood, and where to go on (section 4.6.8). */
static int go_on(struct device *d, u32 endpoint, struct ring *r) {
    u64 next = physical(&r->orders[r->next]);
    return usb_command(ORDER_RESET_ENDPOINT, 0, d->slot, endpoint) == DONE &&
           usb_command(ORDER_SET_NEXT, next | r->cycle, d->slot, endpoint) ==
               DONE;
}

int device_ask(struct device *d, u8 type, u8 request, u16 value, u16 index,
               u16 bytes) {
    u32 in = type >> 7, code = DONE, data = 0;
    u64 question = type | (u64)request << 8 | (u64)value << 16 |
                   (u64)index << 32 | (u64)bytes << 48;
    /* Three orders (section 4.11.2.2). The question is inside of the first one,
     * says bit 6. Bits 16 and 17: is there an answer, and which way? */
    ring_order(&d->control, question, 8,
               ORDER_SETUP << 10 | 1 << 6 | (bytes ? 2 + in : 0) << 16);
    if (bytes)
        data = ring_order(&d->control, physical(d->data), bytes,
                          ORDER_DATA << 10 | in << 16 | REPORT);
    u32 last = ring_order(&d->control, 0, 0,
                          ORDER_STATUS << 10 | REPORT |
                              (bytes && in ? 0 : 1) << 16);
    usb_ring_bell(d->slot, 1);
    if (bytes) code = ring_wait(&d->control, data, 1000);
    if (code == DONE || code == DONE_SHORT)
        code = ring_wait(&d->control, last, 1000);
    if (code == DONE) return bytes ? (int)(bytes - d->control.rest[data]) : 0;
    go_on(d, 1, &d->control); /* it has refused, or it does not answer */
    return -1;
}

int device_clear(struct device *d, u8 address, struct ring *r) {
    enum { ENDPOINT = 2, CLEAR_FEATURE = 1, HALTED = 0 };
    return go_on(d, endpoint_number(address), r) &&
           device_ask(d, ENDPOINT, CLEAR_FEATURE, HALTED, address, 0) == 0;
}

/* ---- describing a device to the controller (sections 6.2.2 to 6.2.5) ----
 *
 * The input begins with two words that say which descriptions follow, then come
 * the one of the whole device and those of its endpoints. */
static u32 *described(struct device *d, u32 which) {
    return (u32 *)(d->input + (1 + which) * usb_context_bytes());
}
static void describe_nothing(struct device *d) {
    memset(d->input, 0, PAGE);
    ((u32 *)d->input)[1] = 1; /* the device itself is always among them */
    memcpy(described(d, 0), d->output, usb_context_bytes());
    described(d, 0)[3] = 0; /* its address: the controller's business */
}
static void describe_endpoint(struct device *d, u32 endpoint, u32 kind,
                              u32 packet, u32 burst, const struct ring *r) {
    ((u32 *)d->input)[1] |= 1u << endpoint;
    u32 *e = described(d, endpoint);
    /* try three times */
    e[1] = 3 << 1 | kind << 3 | burst << 8 | packet << 16;
    e[2] = (u32)physical(&r->orders[r->next]) | r->cycle;
    e[3] = (u32)(physical(r->orders) >> 32);
    e[4] = kind == 4 ? 8 : 1024; /* how long a transfer usually is */
}

int device_open(struct device *d, u8 address, u32 packet, u32 burst,
                struct ring *r) {
    enum { BULK_OUT = 2, BULK_IN = 6 };
    u32 endpoint = endpoint_number(address);
    if (!ring_start(r)) return 0;
    describe_nothing(d);
    /* bits 27 to 31: the highest endpoint in use */
    u32 *whole = described(d, 0);
    if (whole[0] >> 27 < endpoint)
        whole[0] = (whole[0] & ~(31u << 27)) | endpoint << 27;
    describe_endpoint(d, endpoint, address >> 7 ? BULK_IN : BULK_OUT, packet,
                      burst, r);
    if (usb_command(ORDER_CONFIGURE, physical(d->input), d->slot, 0) != DONE)
        return 0;
    usb_attach_ring(d->slot, endpoint, r);
    return 1;
}

/* A device answers at first to address 0, like every new device. The controller
 * gives it an address of its own. 0: it did not work. */
static int introduce(struct device *d) {
    if (usb_command(ORDER_ENABLE_SLOT, 0, 0, 0) != DONE) return 0;
    d->slot = usb_new_slot;
    d->input = usb_pages(1);
    d->output = usb_pages(1);
    d->data = usb_pages(1);
    if (!d->input || !d->output || !d->data || !ring_start(&d->control))
        return 0;
    usb_attach(d->slot, d->output);
    usb_attach_ring(d->slot, 1, &d->control);
    /* Endpoint 0 has a packet size too, and only the device knows it. For some
     * speeds it is fixed, for the others we begin with the usual one. */
    d->packet = d->speed >= FAST ? 512 : d->speed == 2 ? 8 : 64;
    describe_nothing(d);
    u32 *whole = described(d, 0);
    whole[0] = 1u << 27 | d->speed << 20 | d->route;
    whole[1] = d->port << 16;
    whole[2] = d->translator_slot | d->translator_port << 8;
    describe_endpoint(d, 1, 4, d->packet, 0, &d->control);
    if (usb_command(ORDER_ADDRESS_DEVICE, physical(d->input), d->slot, 0) !=
        DONE)
        return 0;
    /* its first 8 bytes fit into every packet size, and the last one says it */
    if (device_ask(d, 0x80, GET_DESCRIPTOR, DEVICE_DESCRIPTION << 8, 0, 8) != 8)
        return 0;
    u32 says = d->speed >= FAST ? 1u << (d->data[7] & 15) : d->data[7];
    if (says != d->packet) {
        d->packet = says;
        describe_nothing(d);
        describe_endpoint(d, 1, 4, says, 0, &d->control);
        if (usb_command(ORDER_EVALUATE, physical(d->input), d->slot, 0) != DONE)
            return 0;
    }
    return device_ask(d, 0x80, GET_DESCRIPTOR, DEVICE_DESCRIPTION << 8, 0,
                      18) == 18;
}

/* ---- hubs (USB 2.0, section 11.24; USB 3.2, section 10.16) ---- */
enum { SET = 3, CLEAR = 1, GET_STATUS = 0, SET_HUB_DEPTH = 12 };
enum { TO_PORT = 0x23, FROM_PORT = 0xa3 };
enum {
    HUB_RESET = 4,
    HUB_POWER = 8,
    HUB_CONNECT_CHANGED = 16,
    HUB_RESET_DONE = 20
};

/* The state of a hub's socket. The low half has PORT_CONNECTED, PORT_ENABLED
 * and, for USB 2, two bits for the speed. */
static u32 hub_port(struct device *hub, u32 port) {
    const u8 *b = hub->data;
    if (device_ask(hub, FROM_PORT, GET_STATUS, 0, (u16)port, 4) != 4) return 0;
    return b[0] | b[1] << 8 | b[2] << 16 | (u32)b[3] << 24;
}

/* Prepares the hub and gives power to its sockets. How many it has. */
static u32 hub_start(struct device *hub) {
    int fast = hub->speed >= FAST;
    if (device_ask(hub, 0x80, GET_DESCRIPTOR, CONFIGURATION << 8, 0, 9) != 9 ||
        device_ask(hub, 0, SET_CONFIGURATION, hub->data[5], 0, 0) < 0 ||
        (fast && device_ask(hub, 0x20, SET_HUB_DEPTH, (u16)hub->depth, 0, 0) <
                     0) ||
        device_ask(hub, 0xa0, GET_DESCRIPTOR, fast ? 0x2a00 : 0x2900, 0,
                   fast ? 12 : 9) < 7)
        return 0;
    u32 sockets = MIN(hub->data[2], 15), features = hub->data[3];
    /* the controller must know that it is one, or it sends nothing through */
    describe_nothing(hub);
    u32 *whole = described(hub, 0);
    whole[0] |= 1 << 26;
    whole[1] = (whole[1] & 0xffffff) | sockets << 24;
    if (hub->speed == 3) whole[2] |= (features >> 5 & 3) << 16;
    if (usb_command(ORDER_CONFIGURE, physical(hub->input), hub->slot, 0) !=
        DONE)
        return 0;
    for (u32 p = 1; p <= sockets; p++)
        device_ask(hub, TO_PORT, SET, HUB_POWER, (u16)p, 0);
    return sockets;
}

/* Resets the socket, which makes the device there answer. Its state. */
static u32 hub_reset(struct device *hub, u32 port) {
    device_ask(hub, TO_PORT, SET, HUB_RESET, (u16)port, 0);
    for (int i = 0; i < 80 && !(hub_port(hub, port) >> HUB_RESET_DONE & 1); i++)
        usb_wait(10);
    device_ask(hub, TO_PORT, CLEAR, HUB_RESET_DONE, (u16)port, 0);
    device_ask(hub, TO_PORT, CLEAR, HUB_CONNECT_CHANGED, (u16)port, 0);
    usb_wait(50); /* 10 are enough for the specification; Linux gives 50 */
    return hub_port(hub, port);
}

static void look_at(struct device new);

static void look_behind(struct device *hub) {
    u32 sockets = hub_start(hub);
    /* the power and the devices need time (USB 2.0, section 7.1.7.3) */
    if (sockets) usb_wait(300);
    for (u32 p = 1; p <= sockets; p++) {
        u32 state = hub_port(hub, p);
        if (!(state & PORT_CONNECTED)) continue;
        if (!(state & PORT_ENABLED)) state = hub_reset(hub, p);
        if (!(state & PORT_ENABLED)) continue;
        struct device d = {
            .speed = hub->speed >= FAST ? hub->speed
                     : state & 1 << 9   ? 2
                     : state & 1 << 10  ? 3
                                        : 1,
            .port = hub->port,
            .route = hub->route | p << 4 * hub->depth,
            .depth = hub->depth + 1,
            .translator_slot = hub->translator_slot,
            .translator_port = hub->translator_port,
        };
        if (hub->speed == 3 && d.speed < 3) {
            d.translator_slot = hub->slot;
            d.translator_port = p;
        }
        look_at(d);
    }
}

static void look_at(struct device new) {
    enum { IS_HUB = 9, DEEPEST = 5 };
    if (count == MOST) return;
    struct device *d = &devices[count++];
    *d = new;
    if (!introduce(d)) return;
    memcpy(d->description, d->data, sizeof d->description);
    if (d->description[4] != IS_HUB)
        d->usable = 1;
    else if (d->depth < DEEPEST)
        look_behind(d);
}

struct device *device_find(int (*wanted)(struct device *d)) {
    for (u32 i = 0; i < count; i++)
        if (devices[i].usable && wanted(&devices[i])) return &devices[i];
    return 0;
}

void devices_list(void) {
    count = 0;
    usb_wait(100); /* until the sockets have noticed what is plugged in */
    for (u32 p = 1; p <= usb_ports(); p++) {
        if (!(usb_port(p) & PORT_CONNECTED)) continue;
        /* A USB 3 device is ready by itself. Others wait for a reset. */
        if (!(usb_port(p) & PORT_ENABLED)) {
            usb_port_set(p, PORT_RESET);
            for (int i = 0; i < 200 && !(usb_port(p) & PORT_RESET_DONE); i++)
                usb_wait(1);
            usb_port_set(p, PORT_RESET_DONE | PORT_CONNECT_CHANGED);
            usb_wait(10); /* USB 2.0, section 7.1.7.5 */
        }
        if (!(usb_port(p) & PORT_ENABLED)) continue;
        look_at((struct device){ .speed = port_speed(usb_port(p)),
                                 .port = p });
    }
}
