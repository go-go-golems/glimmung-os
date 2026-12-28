/* card.c — see card.h */
#include "card.h"
#include "../../lib/usb/part.h"

static struct part ours;

const char *card_find(void) { return part_find(&ours, HISTORY_PART); }
u64 card_blocks(void) { return ours.blocks; }
int card_read(u64 block, u32 n, void *to) {
    return part_read(&ours, block, n, to);
}
int card_write(u64 block, u32 n, const void *from) {
    return part_write(&ours, block, n, from);
}
int card_flush(void) { return part_flush(&ours); }
