/* store.h — the parts of the program store: the card (card.c) and what SQLite
 * asks an operating system for (system.c). */
#pragma once
#include "../../abi/blocks.h"
#include "../../programs/lib/program.h"

/* Blocks of our part of the card that is there now, or 0: there is none. */
u64 desk_open(void);
extern i64 driver_signal; /* 0: the driver looks by itself */
int desk_same_card(void);
