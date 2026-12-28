/* xhci.h — the USB controller. Every PC has one of this design, the Extensible
 * Host Controller Interface. The section numbers here and in xhci.c are from
 * its specification, revision 1.2b.
 *
 * We talk to it through rings in memory. A ring is a page with 256 places for
 * orders of 16 bytes. We write an order into the next place and ring a bell, a
 * register. The controller does what it says, by itself, and writes an event
 * into a ring of its own. The event names the order by its address. We look
 * there for news. The monitor never uses interrupts, and the program usb does.
 * */
#pragma once
#include "../../boot/image.h"

struct order {
    u32 word[4];
};
enum { ORDERS = PAGE / sizeof(struct order) };

struct ring {
    struct order *orders;
    u32 next;  /* the place for the next order */
    u32 cycle; /* what marks an order as new in this round (section 4.9.2) */
    /* What the controller has reported about each order: a completion code, or
     * 0 as long as it is under way. And how many bytes were not needed, or for
     * a command the number of the slot. */
    u8 code[ORDERS];
    u32 rest[ORDERS];
};

/* the completion codes that we tell apart (table 6-90) */
enum { DONE = 1, STALLED = 6, DONE_SHORT = 13 };
/* the kinds of orders (table 6-91). They go into bits 10 to 15 of word 3. */
enum order_kind {
    ORDER_NORMAL = 1,
    ORDER_SETUP,
    ORDER_DATA,
    ORDER_STATUS,
    ORDER_LINK = 6,
    ORDER_ENABLE_SLOT = 9,
    ORDER_ADDRESS_DEVICE = 11,
    ORDER_CONFIGURE,
    ORDER_EVALUATE,
    ORDER_RESET_ENDPOINT,
    ORDER_SET_NEXT = 16
};
enum { REPORT = 1 << 5, REPORT_SHORT = 1 << 2 }; /* word 3: write an event */

/* Takes the controller over from the firmware and starts it afresh. Everything
 * it knew is gone. 0, or what went wrong. Its memory comes from r. */
const char *usb_controller_start(volatile u8 *registers, struct region *r,
                                 u64 ticks_per_ms);
enum { USB_REGISTERS = 64 << 10 };

/* Memory for the controller, filled with 0, or 0. And the address by which the
 * controller knows it. */
void *usb_pages(u32 n);
extern u64 usb_difference; /* between our addresses and those of the controller */
static inline u64 physical(const void *p) { return (u64)p - usb_difference; }

/* Takes the events that have come in. */
void usb_look(void);
/* The controller interrupts us when there are events, 40 us after the last time
 * at the earliest. After each one call usb_interrupted(), and then look. */
void usb_interrupts_on(void);
void usb_interrupted(void);
void usb_wait(u32 ms);

int ring_start(struct ring *r);
/* Puts an order into the ring and returns its place. */
u32 ring_order(struct ring *r, u64 pointer, u32 word2, u32 word3);
/* Waits until the order at this place has been reported: its completion code,
 * or 0: nothing has come within ms. */
u32 ring_wait(struct ring *r, u32 place, u32 ms);

/* A command to the controller itself, and its completion code. For a new
 * device the controller chooses the number of a slot. */
u32 usb_command(enum order_kind kind, u64 pointer, u32 slot, u32 endpoint);
extern u32 usb_new_slot;

/* A device is known by its slot. Each slot has 31 endpoints at most, each with
 * its own ring. contexts is the memory in which the controller describes the
 * device. */
void usb_attach(u32 slot, void *contexts);
void usb_attach_ring(u32 slot, u32 endpoint, struct ring *r);
void usb_ring_bell(u32 slot, u32 endpoint);
u32 usb_context_bytes(void); /* the size of one such description, 32 or 64 */

/* the sockets of the machine itself, from 1 on */
u32 usb_ports(void);
u32 usb_port(u32 port);
enum {
    PORT_CONNECTED = 1 << 0,
    PORT_ENABLED = 1 << 1,
    PORT_RESET = 1 << 4,
    PORT_POWER = 1 << 9,
    PORT_CONNECT_CHANGED = 1 << 17,
    PORT_RESET_DONE = 1 << 21
};
static inline u32 port_speed(u32 state) { return state >> 10 & 15; }
/* Writes these bits of the port, and leaves all others as they are. */
void usb_port_set(u32 port, u32 bits);
