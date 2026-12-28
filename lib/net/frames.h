/* frames.h — what net.c needs from whoever has a network card. The monitor has a
 * USB adapter (monitor/usb/ethernet.c), a program a ring in shared memory
 * (services/http/card.c). */
#pragma once
#include "../base/base.h"

enum { FRAME = 1514 }; /* the longest one, without the card's own checksum */
extern u8 ethernet_address[6];
/* The next frame that has arrived, or 0. It is ours until the next call. */
const u8 *ethernet_receive(u32 *bytes);
/* Room for a frame, or 0: all are under way. Write into it, then send it. */
u8 *ethernet_room(void);
void ethernet_send(u32 bytes);

/* A TCP message for this port has come in this frame. 1: it is for somebody else,
 * who has it now. */
int frame_for_others(const u8 *frame, u32 bytes, u32 port);
extern const u32 http_port; /* and this one is ours */
