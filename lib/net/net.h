/* net.h — from Ethernet frames to messages between two computers. The monitor and
 * the HTTP service of the nucleus's programs are built from these files.
 *
 * We only ever answers. It never has to find out where another
 * computer is, because the frame that asks says where it came from. So there
 * is no table of neighbours, no router and no name service here. */
#pragma once
#include "../base/base.h"

/* address: four numbers with dots. 0: it is not one */
int net_start(const char *address);

/* Handles all frames that have arrived. */
void net_look(void);

/* Numbers in network messages have their highest byte first. */
static inline u16 get16(const u8 *b) { return (u16)(b[0] << 8 | b[1]); }
static inline u32 get32(const u8 *b) {
    return (u32)get16(b) << 16 | get16(b + 2);
}
static inline void set16(u8 *b, u32 v) { b[0] = (u8)(v >> 8), b[1] = (u8)v; }
static inline void set32(u8 *b, u32 v) { set16(b, v >> 16), set16(b + 2, v); }

/* another computer, as it appears in a frame */
struct peer {
    u8 hardware[6]; /* its adapter */
    u32 address;    /* its IP address */
};
enum { IP_ECHO = 1, IP_TCP = 6 };

/* Room for a message of the given kind to this computer, or 0: the adapter has
 * too much to do. Write the message and call net_send. */
enum { NET_MOST = 1480 };
u8 *net_room(void);
void net_send(const struct peer *to, u32 kind, u32 bytes);

/* The sum that protects a TCP message on its way. The message's own field for
 * it has to be 0. Over a message that arrived whole, it is 0. */
u16 net_tcp_sum(const struct peer *other, const u8 *message, u32 bytes);
