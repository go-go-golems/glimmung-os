/* blocks.c — see blocks.h */
#include "blocks.h"
#include "part.h"
#include "storage.h"

static struct part part;

static int serve(struct block_desk *d, u32 what, u64 block, u32 count) {
    if (what == BLOCKS_FLUSH) return part_flush(&part);
    if (count > BLOCKS_MOST) return 0;
    return what == BLOCKS_READ    ? part_read(&part, block, count, d->data)
           : what == BLOCKS_WRITE ? part_write(&part, block, count, d->data)
                                  : 0;
}

int blocks_look(struct block_desk *d) {
    /* card: the same as in the desk, but there others can write */
    static u32 looked_at, card;
    if (!storage_blocks())
        looked_at = card = 0;
    else if (storage_number() != looked_at) {
        looked_at = storage_number();
        card = part_find(&part, STORE_PART) ? 0 : ++d->cards;
        d->blocks = part.blocks;
    }
    int happened = d->card != card ? BLOCKS_CARD : 0;
    __atomic_store_n(&d->card, card, __ATOMIC_RELEASE);
    u32 asked = __atomic_load_n(&d->asked, __ATOMIC_ACQUIRE);
    if (asked == d->answered) return happened;
    d->good = card && d->for_card == card &&
              serve(d, d->what, __atomic_load_n(&d->block, __ATOMIC_RELAXED),
                    __atomic_load_n(&d->count, __ATOMIC_RELAXED));
    __atomic_store_n(&d->answered, asked, __ATOMIC_RELEASE);
    return happened | BLOCKS_SERVED;
}
