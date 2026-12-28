/* Minimal reader for QEMU's trusted virt DTB only. No support for buses,
 * address translation, overlays, arbitrary boards, or reserved-memory. */
#include "../../arch/aarch64/board.h"

static u32 big(const u8 *p) {
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static u64 pair(const u8 *p) { return (u64)big(p) << 32 | big(p + 4); }

static int matches(const u8 *p, u32 n, const char *s) {
    size_t len = strlen(s) + 1;
    return n >= len && !memcmp(p, s, len);
}

static int supported(const struct board *b) {
    u64 region = b->gicr & ~(u64)(BLOCK - 1);
    return b->hvc && b->ram == RAM && b->bytes == RAM_END - RAM &&
           b->uart && b->uart < RAM && !(b->uart % PAGE) &&
           b->cpus && b->mpidr[0] == affinity() &&
           b->ppi >= 16 && b->ppi < 32 && b->gicd && b->gicd < RAM &&
           !(b->gicd % PAGE) && !(b->gicr % PAGE) &&
           b->gicd >= region && b->gicd < b->gicr &&
           b->gicr + b->cpus * RD_SIZE <= region + BLOCK &&
           b->redist_bytes >= b->cpus * RD_SIZE &&
           b->uart / BLOCK != region / BLOCK &&
           /* the programs, if there are any, are a file of their own */
           (!b->bundle || (b->bundle >= RAM + BLOCK && !(b->bundle % PAGE) &&
                           b->bundle < b->bundle_end &&
                           b->bundle_end <= b->dt_block));
}

int read_virt(const u8 *dt, struct board *board);
int read_virt(const u8 *dt, struct board *board) {
    if ((u64)dt < 0x40000000 || (u64)dt > 0x50000000 - 40 ||
        big(dt) != 0xd00dfeed || big(dt + 20) < 17) return 0;
    u32 total = big(dt + 4), pos = big(dt + 8), names = big(dt + 12);
    u32 nlen = big(dt + 32), slen = big(dt + 36);
    if (total > 2 * 1024 * 1024 || (u64)dt + total > 0x50000000 ||
        pos > total || names > total || slen > total - pos ||
        nlen > total - names) return 0;
    board->dt_block = (u64)dt & ~(u64)(BLOCK - 1);
    if (board->dt_block < RAM + BLOCK ||
        (u64)dt + total > board->dt_block + BLOCK) return 0;
    u32 end = pos + slen, ac = 0, sc = 0;
    int depth = 0, chosen = 0, uart = 0, memory = 0, psci = 0;
    u64 addr = 0, size = 0;
    int gic = 0, timer = 0, cpus = 0, cpu = 0;
    u32 irq = 0, cpu_cells = 0;
    u64 rd = 0, span = 0, id = 0;
    while (pos + 4 <= end) {
        u32 tok = big(dt + pos);
        pos += 4;
        if (tok == 1) {
            u32 start = pos;
            while (pos < end && dt[pos]) pos++;
            if (pos == end) return 0;
            if (++depth == 2) {
                chosen = matches(dt + start, end - start, "chosen");
                psci = matches(dt + start, end - start, "psci");
                cpus = matches(dt + start, end - start, "cpus");
                uart = memory = gic = timer = irq = 0;
                addr = size = rd = span = 0;
            } else if (depth == 3 && cpus) {
                cpu = 0;
                id = ~0ull;
            }
            pos = ROUND_UP(pos + 1, 4);
        } else if (tok == 2) {
            if (depth == 3 && cpus && cpu) {
                if (board->cpus == PROCESSORS || (id & ~0xff00ffffffull)) return 0;
                board->mpidr[board->cpus++] = id;
            }
            if (depth == 2 && gic && size >= PAGE) {
                board->gicd = addr;
                board->gicr = rd;
                board->redist_bytes = span;
            }
            if (depth == 2 && timer) board->ppi = irq;
            if (depth == 2 && uart && size >= 0x34 && !board->uart)
                board->uart = addr;
            if (depth == 2 && memory) {
                board->ram = addr;
                board->bytes = size;
            }
            if (--depth < 0) return 0;
        } else if (tok == 3) {
            if (pos + 8 > end) return 0;
            u32 len = big(dt + pos), off = big(dt + pos + 4);
            pos += 8;
            if (off >= nlen || len > end - pos) return 0;
            const u8 *p = dt + pos;
#define KEY(k) matches(dt + names + off, nlen - off, k)
            if (depth == 1 && len == 4) {
                if (KEY("#address-cells")) ac = big(p);
                if (KEY("#size-cells")) sc = big(p);
            } else if (depth == 2) {
                if (cpus && KEY("#address-cells") && len == 4)
                    cpu_cells = big(p);
                if (KEY("reg") && len >= 16) {
                    addr = pair(p);
                    size = pair(p + 8);
                    if (len >= 32) {
                        rd = pair(p + 16);
                        span = pair(p + 24);
                    }
                }
                if (KEY("compatible")) {
                    uart = matches(p, len, "arm,pl011");
                    gic = matches(p, len, "arm,gic-v3");
                    timer = matches(p, len, "arm,armv8-timer");
                }
                /* Third timer specifier is the EL1 virtual timer.
                 * The PPI number in the tree is relative to INTID 16. */
                if (KEY("interrupts") && len >= 36 &&
                    big(p + 24) == 1 && big(p + 28) < 16 &&
                    (big(p + 32) & 15) == 4)
                    irq = 16 + big(p + 28);
                if (KEY("device_type")) memory = matches(p, len, "memory");
                if (psci && KEY("method")) board->hvc = matches(p, len, "hvc");
                if (chosen && KEY("bootargs")) {
                    if (!len || len > sizeof board->settings || p[len - 1])
                        return 0;
                    memcpy(board->settings, p, len);
                }
                /* 4 or 8 bytes, depending on the version of QEMU */
                u64 number = len == 4 ? big(p) : len == 8 ? pair(p) : 0;
                if (chosen && KEY("linux,initrd-start"))
                    board->bundle = number;
                if (chosen && KEY("linux,initrd-end"))
                    board->bundle_end = number;
            } else if (depth == 3 && cpus) {
                if (KEY("device_type")) cpu = matches(p, len, "cpu");
                if (KEY("reg") && len == 4 && cpu_cells == 1) id = big(p);
                if (KEY("reg") && len == 8 && cpu_cells == 2) id = pair(p);
            }
#undef KEY
            pos = ROUND_UP(pos + len, 4);
        } else if (tok == 9) {
            return depth == 0 && ac == 2 && sc == 2 && supported(board);
        } else if (tok != 4) return 0;
    }
    return 0;
}
