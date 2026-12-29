/* xhci.c — see xhci.h.
 *
 * The order of the steps, and the waiting times that are not in the
 * specification, are from devloop, where they have worked on the laptop. */
#include "xhci.h"
#include "../../arch/cpu.h"
#include "../../arch/device.h"

enum { SLOTS = 64, ENDPOINTS = 32 };

/* registers, from the operational base (section 5.4) */
enum {
    COMMAND = 0x00,
    STATUS = 0x04,
    COMMAND_RING = 0x18,
    DEVICES = 0x30,
    CONFIGURE = 0x38,
    FIRST_PORT = 0x400
};
enum { RUN = 1 << 0, RESET = 1 << 1, INTERRUPTS = 1 << 2 }; /* COMMAND */
enum { HALTED = 1 << 0, NOT_READY = 1 << 11 };              /* STATUS */
/* and from the runtime base: the ring of events (section 5.5.2) */
enum { EVENT_INTERRUPTS = 0x20, EVENT_PAUSE = 0x24, EVENT_PARTS = 0x28,
       EVENT_TABLE = 0x30, EVENT_TAKEN = 0x38 };

static volatile u8 *base, *operational, *runtime;
static volatile u32 *bells;
static struct region *memory;
static u64 millisecond;
static u32 ports, context_bytes;

static u64 *devices; /* for each slot the address of its contexts */
static struct ring commands;
static struct ring *rings[SLOTS][ENDPOINTS];
static struct order *events;
static u32 next_event, event_cycle;

u32 usb_new_slot;
u64 usb_difference;

static u32 get(volatile u8 *at) { return device_read(at); }
static void set(volatile u8 *at, u32 v) { device_write(at, v); }
static void set_address(volatile u8 *at, u64 v) {
    set(at, (u32)v);
    set(at + 4, (u32)(v >> 32));
}

/* waits until these bits of a register have this value. 0: they never had */
static int becomes(volatile u8 *at, u32 bits, u32 value, u32 ms) {
    for (u64 start = ticks(); (get(at) & bits) != value; relax())
        if (ticks() - start > ms * millisecond) return 0;
    return 1;
}

void usb_wait(u32 ms) { wait_ticks(ms * millisecond); }

void *usb_pages(u32 n) {
    u64 p = take_pages(memory, n);
    return p ? at(memory, p) : 0;
}

/* ---- rings ---- */
int ring_start(struct ring *r) {
    *r = (struct ring){ .orders = usb_pages(1), .cycle = 1 };
    if (!r->orders) return 0;
    /* the last order leads back to the first. Bit 1: change the cycle bit */
    r->orders[ORDERS - 1] = (struct order){ {
        (u32)physical(r->orders), (u32)(physical(r->orders) >> 32), 0,
        ORDER_LINK << 10 | 1 << 1 } };
    return 1;
}

/* The controller reads on as long as bit 0 of word 3 is the present cycle bit.
 * So this word is written last, when the others are there. */
static void hand_over(struct ring *r, struct order *o, u32 word3) {
    __atomic_store_n(&o->word[3], (word3 & ~1u) | r->cycle, __ATOMIC_RELEASE);
}

u32 ring_order(struct ring *r, u64 pointer, u32 word2, u32 word3) {
    u32 place = r->next++;
    struct order *o = &r->orders[place];
    r->code[place] = 0;
    o->word[0] = (u32)pointer;
    o->word[1] = (u32)(pointer >> 32);
    o->word[2] = word2;
    hand_over(r, o, word3);
    if (r->next == ORDERS - 1) {
        hand_over(r, &r->orders[r->next], r->orders[r->next].word[3]);
        r->next = 0;
        r->cycle ^= 1;
    }
    return place;
}

u32 ring_wait(struct ring *r, u32 place, u32 ms) {
    for (u64 start = ticks(); ticks() - start < ms * millisecond; relax()) {
        usb_look();
        if (r->code[place]) break;
    }
    return r->code[place];
}

/* ---- events (sections 4.9.4 and 6.4.2) ---- */
static void take_event(const struct order *e, u32 word3) {
    enum { TRANSFER = 32, COMMAND_DONE = 33 };
    u32 kind = word3 >> 10 & 63, slot = word3 >> 24,
        endpoint = word3 >> 16 & 31;
    struct ring *r = kind == COMMAND_DONE ? &commands
                     : kind == TRANSFER && slot < SLOTS ? rings[slot][endpoint]
                                                        : 0;
    if (!r) return; /* a port has changed, for example: we look there anyway */
    u64 order = e->word[0] | (u64)e->word[1] << 32;
    u64 place = (order - physical(r->orders)) / sizeof *e;
    if (place >= ORDERS) return;
    r->rest[place] = kind == COMMAND_DONE ? slot : e->word[2] & 0xffffff;
    r->code[place] = (u8)(e->word[2] >> 24);
}

void usb_look(void) {
    u32 taken = 0;
    for (;; taken++) {
        struct order *e = &events[next_event];
        u32 word3 = __atomic_load_n(&e->word[3], __ATOMIC_ACQUIRE);
        if ((word3 & 1) != event_cycle) break;
        take_event(e, word3);
        if (++next_event == ORDERS) {
            next_event = 0;
            event_cycle ^= 1;
        }
    }
    /* how far we are, so that it knows which places are free. Bit 3 is written
     * as 1 to clear it (section 5.5.2.3.3). */
    if (taken)
        set_address(runtime + EVENT_TAKEN,
                    physical(&events[next_event]) | 1 << 3);
}

/* Until it hears this, it does not interrupt again. If there are events behind
 * the place that we name, it does so at once (section 4.17.2). */
void usb_interrupted(void) {
    enum { EVENT = 1 << 3 };
    set(operational + STATUS, EVENT);
    set_address(runtime + EVENT_TAKEN, physical(&events[next_event]) | 1 << 3);
}
/* section 5.5.2. A pause is counted in 250 ns. It may believe that it has
 * interrupted us already, for an event from before. */
void usb_interrupts_on(void) {
    enum { WAITS = 1 << 0, ON = 1 << 1, PAUSE = 160 };
    set(runtime + EVENT_PAUSE, PAUSE);
    set(runtime + EVENT_INTERRUPTS, WAITS | ON);
    set(operational + COMMAND, get(operational + COMMAND) | INTERRUPTS);
    usb_interrupted();
}

/* ---- commands and devices ---- */
u32 usb_command(enum order_kind kind, u64 pointer, u32 slot, u32 endpoint) {
    u32 place = ring_order(&commands, pointer, 0,
                           slot << 24 | endpoint << 16 | (u32)kind << 10);
    usb_ring_bell(0, 0);
    u32 code = ring_wait(&commands, place, 500);
    usb_new_slot = commands.rest[place];
    return code;
}

void usb_attach(u32 slot, void *contexts) {
    devices[slot] = physical(contexts);
}
void usb_attach_ring(u32 slot, u32 endpoint, struct ring *r) {
    rings[slot][endpoint] = r;
}
void usb_ring_bell(u32 slot, u32 endpoint) {
    device_write(&bells[slot], endpoint);
}
u32 usb_context_bytes(void) { return context_bytes; }

/* ---- ports (section 5.4.8) ---- */
static volatile u8 *port_register(u32 port) {
    return operational + FIRST_PORT + 16 * (port - 1);
}
u32 usb_ports(void) { return ports; }
u32 usb_port(u32 port) { return get(port_register(port)); }
void usb_port_set(u32 port, u32 bits) {
    /* Several bits of this register are cleared by writing a 1, and "enabled"
     * is one of them. Only these are safe to write back as they were read. */
    const u32 keep = 15u << 5 | PORT_POWER | 3u << 14 | 7u << 25;
    set(port_register(port), (usb_port(port) & keep) | bits);
}

/* ---- the start (section 4.2) ---- */

/* The firmware may use the controller itself, for a keyboard. A flag says so,
 * and another one asks it to stop (section 7.1). */
static void take_from_firmware(u32 capabilities) {
    enum { LEGACY = 1, FIRMWARE_OWNS = 1 << 16, WE_OWN = 1 << 24 };
    for (u32 offset = capabilities >> 16 << 2; offset;) {
        volatile u8 *c = base + offset;
        u32 head = get(c), next = head >> 8 & 255;
        if ((head & 255) == LEGACY) {
            set(c, head | WE_OWN);
            /* after a second we take it anyway, as Linux does */
            if (!becomes(c, FIRMWARE_OWNS, 0, 1000))
                set(c, get(c) & ~(u32)FIRMWARE_OWNS);
            /* no more interrupts for the firmware; bits 29 to 31 clear those
             * that wait */
            set(c + 4, (get(c + 4) & 0x000e1fee) | 7u << 29);
        }
        offset = next ? offset + (next << 2) : 0;
    }
}

const char *usb_controller_start(volatile u8 *registers, struct region *r,
                                 u64 ticks_per_ms) {
    base = registers;
    memory = r;
    usb_difference = r->seen_at;
    millisecond = ticks_per_ms;
    memset(rings, 0, sizeof rings);
    /* section 5.3 */
    operational = base + (get(base) & 255);
    u32 sizes = get(base + 0x04), more = get(base + 0x08),
        capabilities = get(base + 0x10);
    bells = (volatile u32 *)(base + (get(base + 0x14) & ~3u));
    runtime = base + (get(base + 0x18) & ~31u);
    ports = sizes >> 24;
    context_bytes = capabilities & 1 << 2 ? 64 : 32;

    take_from_firmware(capabilities);
    volatile u8 *command = operational + COMMAND;
    volatile u8 *status = operational + STATUS;
    if (!becomes(status, NOT_READY, 0, 5000)) return "it does not get ready";
    set(command, get(command) & ~(u32)(RUN | INTERRUPTS));
    if (!becomes(status, HALTED, HALTED, 32)) return "it does not stop";
    set(command, RESET);
    usb_wait(1); /* some may not be read directly after this */
    if (!becomes(command, RESET, 0, 1000) ||
        !becomes(status, NOT_READY, 0, 1000))
        return "its reset does not end";

    devices = usb_pages(1);
    events = usb_pages(1);
    u64 *event_table = usb_pages(1);
    if (!devices || !events || !event_table || !ring_start(&commands))
        return "there is no memory for it";
    /* pages in which it keeps notes of its own (section 4.20) */
    u32 notes = (more >> 21 & 31) << 5 | more >> 27;
    if (notes) {
        u64 *list = usb_pages(ROUND_UP(notes * 8, PAGE) / PAGE);
        u8 *pages = usb_pages(notes);
        if (!list || !pages) return "there is no memory for its notes";
        for (u32 i = 0; i < notes; i++) list[i] = physical(pages + i * PAGE);
        devices[0] = physical(list);
    }
    set(operational + CONFIGURE, MIN(sizes & 255, SLOTS - 1));
    set_address(operational + DEVICES, physical(devices));
    set_address(operational + COMMAND_RING, physical(commands.orders) | 1);
    /* the events have one page, and a table says so (section 6.5) */
    next_event = 0;
    event_cycle = 1;
    event_table[0] = physical(events);
    event_table[1] = ORDERS;
    set(runtime + EVENT_PARTS, 1);
    set_address(runtime + EVENT_TAKEN, physical(events));
    set_address(runtime + EVENT_TABLE, physical(event_table));

    set(command, RUN);
    if (!becomes(status, HALTED, 0, 20)) return "it does not run";
    for (u32 p = 1; p <= ports; p++)
        if (!(usb_port(p) & PORT_POWER)) usb_port_set(p, PORT_POWER);
    return 0;
}
