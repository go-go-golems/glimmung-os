/* card.h — the part of a memory card on which files.c keeps a database. Its
 * blocks have 4096 bytes and are numbered from its own beginning. Whoever uses
 * files.c says how they are reached: the monitor in monitor/history/card.c, the
 * program store in services/store/card.c. */
#pragma once
#include "../base/base.h"

/* 1 if it has worked. Whoever asks for a block outside of the part, or wants to
 * write block 0, gets a 0. */
int card_read(u64 block, u32 n, void *to);
int card_write(u64 block, u32 n, const void *from);
int card_flush(void);
