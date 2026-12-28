/* share.h — the nucleus's programs use our network adapter, too. They have no
 * adapter of their own until they can drive one. For them it looks like a
 * network card made of memory (abi/ring.h). TCP messages for our port are ours,
 * all others go there. */
#pragma once
#include "nucleus.h"

/* Takes the pages from r. Their physical address for the boot record of the
 * nucleus, or 0. */
u64 share_start(struct region *r);
/* A new nucleus: its programs know nothing of what is in the rings. */
void share_begin(const struct nucleus *n);
/* Sends what the programs have written, and does what they want from the card.
 * */
void share_look(void);
