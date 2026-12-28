/* ethernet.h — a network adapter at the USB controller. It has to know the
 * Ethernet Control Model, in which every transfer is one Ethernet frame. Most
 * adapters do, also those that prefer a protocol of their own. */
#pragma once
#include "../../lib/net/frames.h"
#include "device.h"

/* Looks for an adapter and starts it. 0, or why there is none. The controller
 * has to be started before, and the devices listed. */
const char *ethernet_start(void);

/* 1 if a transfer has failed: the adapter is probably gone */
int ethernet_lost(void);
/* Asks the adapter whether it is there, unless a frame has shown it since the
 * last call. If a plug is pulled out, not every controller reports the
 * transfers that were under way. */
void ethernet_check(void);
