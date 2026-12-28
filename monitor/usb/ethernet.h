/* ethernet.h — a network adapter at the USB controller. It has to know the
 * Ethernet Control Model, in which every transfer is one Ethernet frame. Most
 * adapters do, also those that prefer a protocol of their own. */
#pragma once
#include "device.h"

/* the longest frame, without the checksum that the adapter adds */
enum { FRAME = 1514 };

/* Looks for an adapter and starts it. 0, or why there is none. The controller
 * has to be started before, and the devices listed. */
const char *ethernet_start(void);
extern u8 ethernet_address[6]; /* the adapter's own */

/* The next frame that has arrived, or 0. It is ours until the next call. */
const u8 *ethernet_receive(u32 *bytes);
/* Room for a frame to be sent, or 0: all are under way. Write into it, then
 * send it. */
u8 *ethernet_room(void);
void ethernet_send(u32 bytes);
/* 1 if a transfer has failed: the adapter is probably gone */
int ethernet_lost(void);
/* Asks the adapter whether it is there, unless a frame has shown it since the
 * last call. If a plug is pulled out, not every controller reports the
 * transfers that were under way. */
void ethernet_check(void);
