/* card.h — the part of the memory card that belongs to the history. */
#pragma once
#include "../../lib/store/card.h"

/* Looks for it on the card. 0, or why nothing must be written there. */
const char *card_find(void);
u64 card_blocks(void);
