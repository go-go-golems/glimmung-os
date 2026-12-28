/* blocks.h — how a program asks for blocks of the memory card. It shares these
 * pages with whoever drives the card reader: the program usb, or the monitor.
 *
 * There is one order at a time. The program writes it and raises "asked". The
 * driver does it, writes "good" and sets "answered" to the same number. If the
 * driver ends in between, the next one answers. So an order is never still on
 * its way when the next one is given. */
#pragma once
#include "ring.h"

enum { BLOCKS_MOST = 64 };
struct block_desk {
    /* by the driver. card: 0 if there is none, otherwise a number that is
     * another one whenever it can be another card */
    u32 card, cards, answered, good;
    u64 blocks;
    /* by the program. An order for a card that is not there any more fails. */
    u32 asked, for_card;
    enum { BLOCKS_READ = 1, BLOCKS_WRITE, BLOCKS_FLUSH } what;
    u32 count;
    u64 block;
    u8 unused[PAGE - 48];
    u8 data[BLOCKS_MOST][PAGE];
};
_Static_assert(sizeof(struct block_desk) == (1 + BLOCKS_MOST) * PAGE, "pages");

/* It lies behind the network card. */
#define PROGRAM_BLOCKS (PROGRAM_NET + sizeof(struct net_ring))
enum { SHARED_BYTES = sizeof(struct net_ring) + sizeof(struct block_desk) };
