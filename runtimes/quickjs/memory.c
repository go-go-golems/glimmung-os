/* memory.c — malloc, realloc and free for the engine. The idea is that of
 * js/arena.c in devloop.
 *
 * The memory is one piece without gaps, and it only grows. It is a row of
 * blocks. In front of each one are the size of the block before it and its own
 * size, so both neighbours can be found, and free neighbours are joined at
 * once. The last block has no contents and is never free, so that nobody looks behind
 * the end. */
#include <stdlib.h>
#include "../../programs/lib/program.h"
#include "js.h"

#define BEGIN 0x20000000ull
enum { STEP = 1 << 20, RESERVE = 1 << 16 };
enum { HEAD = 16, LEAST = 32, USED = 1, LISTS = 40 };

struct block {
    u64 before; /* the size of the block before this one, 0: it is the first */
    u64 size;   /* with this head; the lowest bit says that it is in use */
    struct block *next, *previous; /* only while it is free */
};
static struct block *lists[LISTS]; /* free ones; list i: from 2^i bytes on */
static struct block *last;
/* When there is no more, this one is given back. The code that asked for too
 * much ends, and there is enough to say so. */
static void *reserve;
static int was_short;

static u64 size_of(const struct block *b) { return b->size & ~15ull; }
static struct block *after(struct block *b) {
    return (struct block *)((u8 *)b + size_of(b));
}
static int list_of(u64 size) { return 63 - __builtin_clzll(size); }

static void unlist(struct block *b) {
    if (b->previous)
        b->previous->next = b->next;
    else
        lists[list_of(b->size)] = b->next;
    if (b->next) b->next->previous = b->previous;
}

/* this block is free now; its neighbours may be free as well */
static void release(struct block *b) {
    u64 size = size_of(b);
    struct block *n = after(b);
    if (!(n->size & USED)) {
        unlist(n);
        size += n->size;
    }
    struct block *p = (struct block *)((u8 *)b - b->before);
    if (p != b && !(p->size & USED)) {
        unlist(p);
        size += p->size;
        b = p;
    }
    struct block **list = &lists[list_of(size)];
    b->size = size;
    b->previous = 0;
    b->next = *list;
    if (*list) (*list)->previous = b;
    *list = b;
    after(b)->before = size;
}

static int grow(u64 need) {
    u64 bytes = ROUND_UP(need + HEAD, STEP);
    struct block *b = last ? last : (struct block *)BEGIN;
    u64 at = last ? (u64)last + HEAD : BEGIN;
    if (memory_more((void *)at, bytes)) return 0;
    last = (struct block *)(at + bytes - HEAD);
    last->size = HEAD | USED;
    b->size = ((u64)last - (u64)b) | USED;
    release(b);
    return 1;
}

/* keeps the first bytes of a block, and the rest is free */
static void cut(struct block *b, u64 need) {
    u64 rest = size_of(b) - need;
    if (rest < LEAST) return;
    b->size = need | USED;
    struct block *r = after(b);
    r->before = need;
    r->size = rest | USED;
    release(r);
}

static struct block *block_of(void *p) {
    struct block *b = (struct block *)((u8 *)p - HEAD);
    if (!(b->size & USED) || after(b)->before != size_of(b)) {
        say("the engine's memory is damaged at %llx", (u64)p);
        end(-1);
    }
    return b;
}

static u64 needed(size_t n) { return MAX(ROUND_UP(n + HEAD, 16), LEAST); }

void *malloc(size_t n) {
    u64 need = needed(n);
    while (n < 1ull << 32) {
        /* in the first list some are too small, in all others none */
        for (int i = list_of(need); i < LISTS; i++)
            for (struct block *b = lists[i]; b; b = b->next) {
                if (b->size < need) continue;
                unlist(b);
                b->size |= USED;
                cut(b, need);
                return (u8 *)b + HEAD;
            }
        if (!grow(need)) break;
    }
    was_short = 1;
    void *r = reserve;
    reserve = 0;
    free(r);
    return 0;
}

void free(void *p) {
    if (p) release(block_of(p));
}

size_t malloc_usable_size(void *p) {
    return p ? size_of(block_of(p)) - HEAD : 0;
}

void *realloc(void *p, size_t n) {
    if (!p) return malloc(n);
    struct block *b = block_of(p), *next = after(b);
    u64 need = needed(n), have = size_of(b);
    /* what lies behind it may be free, and then nothing has to be moved */
    if (have < need && !(next->size & USED) && have + next->size >= need) {
        unlist(next);
        b->size += next->size;
        have = size_of(b);
        after(b)->before = have;
    }
    if (have >= need) {
        cut(b, need);
        return p;
    }
    void *to = malloc(n);
    if (!to) return 0;
    memcpy(to, p, have - HEAD);
    free(p);
    return to;
}

int memory_was_short(void) { return was_short; }
void memory_reserve(void) {
    was_short = 0;
    if (!reserve) reserve = malloc(RESERVE);
}
