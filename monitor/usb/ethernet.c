/* ethernet.c — see ethernet.h */
#include "ethernet.h"

/* A pipe is an open endpoint and as many buffers as may be under way. Buffer
 * number i % BUFFERS belongs to the i-th transfer, and the controller finishes
 * them in this order. */
enum { BUFFERS = 64, BUFFER = PAGE / 2 };
struct pipe {
    struct device *device;
    struct ring ring;
    u8 address;
    u32 packet, burst;
    u8 *buffers;
    u32 place[BUFFERS]; /* of its order in the ring */
    u32 begun, ended;   /* transfers since the start */
};
static struct pipe in, out;
static int lost, holding;
static u32 checked; /* so many frames had come at the last check */
u8 ethernet_address[6];

/* what we need to know from the adapter's description */
static struct {
    u8 configuration, control, data, setting, address_text;
} adapter;

static u8 *buffer(const struct pipe *p, u32 i) {
    return p->buffers + i % BUFFERS * BUFFER;
}

static void begin(struct pipe *p, u32 bytes) {
    u32 i = p->begun++;
    p->place[i % BUFFERS] =
        ring_order(&p->ring, physical(buffer(p, i)), bytes,
                   ORDER_NORMAL << 10 | REPORT | REPORT_SHORT);
    /* A transfer ends with a packet that is not full. If the last one is full,
     * an empty one has to follow. */
    if (p == &out && bytes % p->packet == 0)
        ring_order(&p->ring, 0, 0, ORDER_NORMAL << 10);
}

/* 1 if the oldest transfer has ended */
static int oldest_ended(const struct pipe *p) {
    if (p->ended == p->begun) return 0;
    u8 code = p->ring.code[p->place[p->ended % BUFFERS]];
    if (code && code != DONE && code != DONE_SHORT) lost = 1;
    return code != 0;
}

/* ---- finding out what the adapter is ----
 *
 * The description of a configuration is a list. Each entry begins with its
 * length and its kind. Entries belong to the interface before them. */
static int understand(const u8 *list, u32 bytes) {
    enum { INTERFACE = 4, ENDPOINT = 5, MORE = 0x24, COMPANION = 0x30 };
    enum { ETHERNET_CONTROL = 0x0206, DATA = 0x0a };
    u32 kind = 0, setting = 0, number = 0;
    int control = 0;
    struct pipe *last = 0;
    in.address = out.address = 0;
    for (u32 i = 0; i + 2 <= bytes && list[i] >= 2 && i + list[i] <= bytes;
         i += list[i]) {
        const u8 *e = list + i;
        if (e[1] == INTERFACE) {
            number = e[2];
            setting = e[3];
            kind = (u32)e[5] << 8 | e[6];
            if (kind == ETHERNET_CONTROL) {
                adapter.control = (u8)number;
                control = 1;
            }
        }
        /* it says where its address is written, and which interface has the
         * data */
        if (e[1] == MORE && kind == ETHERNET_CONTROL) {
            if (e[2] == 0x0f) adapter.address_text = e[3];
            if (e[2] == 0x06) adapter.data = e[4];
        }
        if (e[1] == ENDPOINT) last = 0;
        if (e[1] == ENDPOINT && kind >> 8 == DATA && control &&
            number == adapter.data && (e[3] & 3) == 2) {
            last = e[2] >> 7 ? &in : &out;
            last->address = e[2];
            last->packet = (e[4] | e[5] << 8) & 0x7ff;
            last->burst = 0;
            adapter.setting = (u8)setting;
        }
        if (e[1] == COMPANION && last) last->burst = e[2];
    }
    return control && in.address && out.address;
}

/* its address is a text of 12 digits with 2 bytes each */
static int read_address(struct device *d) {
    enum { ENGLISH = 0x0409 };
    if (!adapter.address_text ||
        device_ask(d, 0x80, GET_DESCRIPTOR,
                   (u16)(TEXT << 8 | adapter.address_text), ENGLISH, 64) < 26)
        return 0;
    for (int i = 0; i < 12; i++) {
        u32 c = d->data[2 + 2 * i];
        u32 digit = c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
        if (digit > 15) return 0;
        ethernet_address[i / 2] = (u8)(ethernet_address[i / 2] << 4 | digit);
    }
    return 1;
}

/* An adapter can offer several configurations, and this protocol may be in any
 * of them. */
static int is_adapter(struct device *d) {
    u32 configurations = d->description[17];
    for (u32 c = 0; c < configurations; c++) {
        u16 which = (u16)(CONFIGURATION << 8 | c);
        if (device_ask(d, 0x80, GET_DESCRIPTOR, which, 0, 9) != 9) return 0;
        u16 bytes = (u16)MIN(d->data[2] | d->data[3] << 8, PAGE);
        int got = device_ask(d, 0x80, GET_DESCRIPTOR, which, 0, bytes);
        if (got < 9) return 0;
        adapter.configuration = d->data[5];
        if (understand(d->data, (u32)got)) return read_address(d);
    }
    return 0;
}

static int open_pipe(struct pipe *p, struct device *d) {
    p->device = d;
    p->begun = p->ended = 0;
    p->buffers = usb_pages(BUFFERS * BUFFER / PAGE);
    return p->buffers &&
           device_open(d, p->address, p->packet, p->burst, &p->ring);
}

const char *ethernet_start(void) {
    enum { SET_FILTER = 0x43, OURS_AND_EVERYBODYS = 0x0e };
    lost = holding = 0;
    in.device = 0;
    struct device *d = device_find(is_adapter);
    if (!d) return "no network adapter is plugged in";
    if (device_ask(d, 0x00, SET_CONFIGURATION, adapter.configuration, 0, 0) <
            0 ||
        device_ask(d, 0x01, SET_INTERFACE, adapter.setting, adapter.data, 0) <
            0 ||
        !open_pipe(&in, d) || !open_pipe(&out, d))
        return "the network adapter does not start";
    /* not all of them know this request, and those pass on what we need */
    device_ask(d, 0x21, SET_FILTER, OURS_AND_EVERYBODYS, adapter.control, 0);
    while (in.begun < BUFFERS) begin(&in, BUFFER);
    usb_ring_bell(d->slot, endpoint_number(in.address));
    return 0;
}

/* ---- frames ---- */
const u8 *ethernet_receive(u32 *bytes) {
    if (!in.device) return 0;
    if (holding) { /* the buffer of the last call is free now */
        holding = 0;
        in.ended++;
        begin(&in, BUFFER);
        usb_ring_bell(in.device->slot, endpoint_number(in.address));
    }
    if (!oldest_ended(&in) || lost) return 0;
    holding = 1;
    *bytes = BUFFER - in.ring.rest[in.place[in.ended % BUFFERS]];
    return buffer(&in, in.ended);
}

u8 *ethernet_room(void) {
    if (!in.device) return 0;
    while (oldest_ended(&out)) out.ended++;
    return lost || out.begun - out.ended == BUFFERS ? 0
                                                    : buffer(&out, out.begun);
}

void ethernet_send(u32 bytes) {
    begin(&out, bytes);
    usb_ring_bell(out.device->slot, endpoint_number(out.address));
}

int ethernet_lost(void) { return lost; }

void ethernet_check(void) {
    enum { GET_STATUS = 0 };
    if (in.device && !lost && checked == in.ended &&
        device_ask(in.device, 0x80, GET_STATUS, 0, 0, 2) != 2)
        lost = 1;
    checked = in.ended;
}
