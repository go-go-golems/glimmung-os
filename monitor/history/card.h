/* card.h — the part of the memory card that belongs to the history. Its blocks
 * have 4096 bytes and are numbered from its own beginning. */
#pragma once
#include "../../lib/base/base.h"

/* Looks for it on the card. 0, or why nothing must be written there. */
const char *card_find(void);
u64 card_blocks(void);

/* 1 if it has worked. Whoever asks for a block outside of our part, or wants to
 * write block 0, gets a 0. */
int card_read(u64 block, u32 n, void *to);
int card_write(u64 block, u32 n, const void *from);
int card_flush(void);
