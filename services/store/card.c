/* card.c — the blocks of lib/store/card.h, asked for at the desk of
 * abi/blocks.h. Whoever sits on the other side drives the card reader. */
#include "../../lib/store/card.h"
#include "store.h"

static struct block_desk *const desk = (void *)PROGRAM_BLOCKS;
static u32 card; /* the one that we have opened */
i64 driver_signal;

u64 desk_open(void) {
    card = __atomic_load_n(&desk->card, __ATOMIC_ACQUIRE);
    return card ? desk->blocks : 0;
}
int desk_same_card(void) {
    return __atomic_load_n(&desk->card, __ATOMIC_ACQUIRE) == card;
}

static int answered(void) {
    enum { PATIENCE = 10000 };
    u64 until = now() + PATIENCE * (u64)MS;
    while (__atomic_load_n(&desk->answered, __ATOMIC_ACQUIRE) != desk->asked) {
        if (now() > until) return 0;
        rest(20000);
    }
    return 1;
}
static int order(u32 what, u64 block, u32 n) {
    desk->what = what;
    desk->block = block;
    desk->count = n;
    desk->for_card = card;
    __atomic_store_n(&desk->asked, desk->asked + 1, __ATOMIC_RELEASE);
    if (driver_signal) call(CALL_SIGNAL, (u64)driver_signal, 0, 0, 0);
    return answered() && desk->good;
}

int card_read(u64 block, u32 n, void *to) {
    if (n > BLOCKS_MOST || !answered() || !order(BLOCKS_READ, block, n))
        return 0;
    memcpy(to, desk->data, n * PAGE);
    return 1;
}
/* answered(): one of a store before us can still be on its way */
int card_write(u64 block, u32 n, const void *from) {
    if (n > BLOCKS_MOST || !answered()) return 0;
    memcpy(desk->data, from, n * PAGE);
    return order(BLOCKS_WRITE, block, n);
}
int card_flush(void) { return answered() && order(BLOCKS_FLUSH, 0, 0); }
