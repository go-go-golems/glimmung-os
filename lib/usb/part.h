/* part.h — the parts of a memory card that are ours. There are two: one for the
 * monitor's history, and one for what the services keep. */
#pragma once
#include "../base/base.h"

struct part {
    u64 first, blocks; /* 0 blocks: we have none */
};
enum part_kind { HISTORY_PART, STORE_PART };
/* Looks for it on the card of storage.h. 0, or why nothing must be written
 * there. */
const char *part_find(struct part *p, enum part_kind kind);

/* 1 if it has worked. A block outside of the part, or writing block 0: 0. */
int part_read(const struct part *p, u64 block, u32 n, void *to);
int part_write(const struct part *p, u64 block, u32 n, const void *from);
int part_flush(const struct part *p);
