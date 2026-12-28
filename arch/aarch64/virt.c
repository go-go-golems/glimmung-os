/* Minimal reader for QEMU's trusted virt DTB only. No support for buses,
 * address translation, overlays, arbitrary boards, or reserved-memory. */
#include "arm.h"

static u32 big(const u8 *p) {
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static u64 pair(const u8 *p) { return (u64)big(p) << 32 | big(p + 4); }

static int matches(const u8 *p, u32 n, const char *s) {
    size_t len = strlen(s) + 1;
    return n >= len && !memcmp(p, s, len);
}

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
                uart = memory = addr = size = 0;
            }
            pos = ROUND_UP(pos + 1, 4);
        } else if (tok == 2) {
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
                if (KEY("reg") && len == 16) {
                    addr = pair(p);
                    size = pair(p + 8);
                }
                if (KEY("compatible")) uart = matches(p, len, "arm,pl011");
                if (KEY("device_type")) memory = matches(p, len, "memory");
                if (psci && KEY("method")) board->hvc = matches(p, len, "hvc");
                if (chosen && KEY("bootargs")) {
                    if (len < 7 || len > sizeof board->trial + 6 ||
                        memcmp(p, "trial=", 6) || p[len - 1]) return 0;
                    memcpy(board->trial, p + 6, len - 6);
                }
            }
#undef KEY
            pos = ROUND_UP(pos + len, 4);
        } else if (tok == 9) {
            return depth == 0 && ac == 2 && sc == 2 && board->hvc &&
                   board->ram == 0x40000000 && board->bytes == 0x10000000 &&
                   board->uart && board->uart < board->ram &&
                   !(board->uart & (PAGE - 1));
        } else if (tok != 4) return 0;
    }
    return 0;
}
