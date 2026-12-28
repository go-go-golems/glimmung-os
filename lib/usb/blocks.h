/* blocks.h — serves the desk of abi/blocks.h with the store's part of the card.
 * */
#pragma once
#include "../../abi/blocks.h"

/* Call it again and again. What has happened, or 0. After BLOCKS_CARD the other
 * side has to be interrupted, because it does not look for a card by itself. It
 * may be a broken program: it can only reach the store's part. */
enum { BLOCKS_SERVED = 1, BLOCKS_CARD = 2 };
int blocks_look(struct block_desk *d);
