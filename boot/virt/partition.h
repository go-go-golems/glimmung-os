/* Boot-time division of a two-CPU virt board. The first and last pages
 * of the reserved block hold a test word and a private boot record. */
#pragma once
#include "../../arch/aarch64/board.h"

enum { PRIVATE = RAM_END - BLOCK, PEER_LOAD = PRIVATE + PAGE,
       PEER_RECORD = RAM_END - PAGE };
#define MARK 0x474c494d4d554e47ull

struct probe {
    u64 mark, ready, replies;
};

struct peer_record {
    struct boot_info boot;
    struct firmware_range map;
    u64 affinity, root;
};

int partition(struct board *b);
int start_peer(const struct boot_info *first, const struct board *b);
