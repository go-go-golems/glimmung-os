/* Only the raw loader writes the second kernel's physical memory. */
#include "partition.h"
#include "../../arch/aarch64/cpu.h"
#include "../../arch/aarch64/psci.h"

void forget_cached(const void *from, const void *to);

_Static_assert(sizeof(struct peer_record) <= PAGE, "record exceeds page");

int partition(struct board *b) {
    char *t = b->trial;
    if (!memcmp(t, "watch-", 6)) {
        if (!same_text(t + 6, "stack") && !same_text(t + 6, "memory") &&
            !same_text(t + 6, "hang")) return 0;
        size_t n = strlen(t + 6);
        for (size_t i = 0; i <= n; ++i) t[i] = t[i + 6];
    } else if (!same_text(t, "neighbour")) return 1;
    if (b->cpus != 2 || b->dt_block == PRIVATE) return 0;
    b->cpus = 1;
    b->kept = PRIVATE;
    return 1;
}

int start_peer(const struct boot_info *first, const struct board *b) {
    struct peer_record *r = (void *)PEER_RECORD;
    memset(r, 0, sizeof *r);
    r->affinity = b->mpidr[1];
    r->root = first->tables;
    r->map = *(const struct firmware_range *)first->map;
    r->boot = (struct boot_info){
        .magic = BOOT_MAGIC, .version = BOOT_VERSION, .size = sizeof r->boot,
        .boot_number = 1, .start_number = 1, .processor_count = 1,
        .serial_port = first->serial_port, .ticks_per_ms = first->ticks_per_ms,
        .loader_started = first->loader_started,
        .loader_finished = first->loader_finished,
        .map = (u64)&r->map, .map_bytes = sizeof r->map,
        .map_stride = sizeof r->map, .used_count = 1,
        .used = {{ .start = PRIVATE, .pages = BLOCK / PAGE,
                   .use = USE_OWN_MEMORY }}
    };
    struct probe *probe = (void *)PRIVATE;
    *probe = (struct probe){ .mark = MARK };
    /* We write past the caches, and it will read through them. */
    forget_cached(probe, probe + 1);
    forget_cached(r, r + 1);
    if (cpu_on(r->affinity, PEER_LOAD, PEER_RECORD)) return 0;
    /* Still in the physical bootstrap. Drop this access on the high jump. */
    u64 until = ticks() + 3000 * first->ticks_per_ms;
    /* It sends this word to memory (to_memory), because we do not see caches. */
    while (!*(volatile u64 *)&probe->ready)
        if (ticks() >= until) return 0;
    return 1;
}
