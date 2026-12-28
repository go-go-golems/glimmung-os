/* Check the hardware's root against the linked image and the bitmap.
 * A bad table address never becomes a pointer, even if it names RAM. */
#include "../memory/frames.h"
#include "../../arch/aarch64/board.h"
#include "../../lib/kernel/log.h"

extern u8 __ro[], __rw[], __stack_bottom[], __stack1_top[], __stack_top[];
enum { TABLES = 11 }; /* boot/virt/tables.h */
extern u64 tables[TABLES][512];

struct walk {
    const struct frames *frames;
    struct text *why;
    u64 first, seen, covered;
};

static u64 physical(const void *symbol) {
    return (u64)symbol - IMAGE_BASE + LOAD;
}

static int wrong(struct walk *w, const char *reason, u64 address) {
    put(w->why, "arm walk: %s at 0x%llx", reason, address);
    return 0;
}

static int device_page(u64 va) {
    u64 p = va - DIRECT;
    if (p == board.uart || p == board.gicd) return 1;
    u64 offset = p - board.gicr;
    return offset / RD_SIZE < board.cpus &&
           (offset % RD_SIZE == 0 || offset % RD_SIZE == SGI_OFFSET);
}

/* This is the policy, derived from the VA and linker boundaries. It
 * deliberately does not ask the mapper to generate a second copy. */
static int leaf(struct walk *w, u64 va, u64 entry, u64 size) {
    u64 pa = entry & 0x0000fffffffff000ull;
    u64 target;
    int device = 0, write = 1, execute = 0, owned = 0;
    u64 stack = STACK_TOP - STACK_PAGES * PAGE;
    u64 other = stack - (STACK_PAGES + 1) * PAGE;
    if (va >= IMAGE_BASE && va < (u64)__stack_bottom) {
        target = va - IMAGE_BASE + LOAD;
        write = va >= (u64)__rw;
        execute = va < (u64)__ro;
        owned = 1;
    } else if (va >= stack && va < STACK_TOP) {
        target = physical(__stack1_top) + (va - stack);
        owned = 1;
    } else if (va >= other && va < stack - PAGE) {
        target = physical(__stack_bottom) + (va - other);
        owned = 1;
    } else if (va >= DIRECT + RAM && va < DIRECT + RAM_END) {
        target = va - DIRECT;
        if (target >= board.dt_block && target < board.dt_block + BLOCK)
            return wrong(w, "mapped device tree", va);
        if (board.kept && target >= board.kept && target < board.kept + BLOCK)
            return wrong(w, "mapped reserved memory", va);
        write = target < LOAD || target >= physical(__rw);
    } else if (device_page(va)) {
        target = va - DIRECT;
        device = 1;
    } else {
        return wrong(w, "unexpected mapping", va);
    }
    if (size == BLOCK && (owned || device || target < RAM + BLOCK))
        return wrong(w, "block hides page permissions", va);
    if (pa != target || (pa & (size - 1)))
        return wrong(w, "wrong physical address", va);

    /* Bits 54 and 53 are UXN and PXN. AP[2] is read-only, AP[1] must
     * disallow EL0. Require every attribute, including AF, SH and AttrIndx. */
    u64 attrs = (1ull << 54) | (1ull << 10) | (device ? 0 : 0x304);
    if (!execute) attrs |= 1ull << 53;
    if (!write) attrs |= 1ull << 7;
    if (entry != (pa | attrs | (size == PAGE ? 3 : 1)))
        return wrong(w, "wrong permissions or attributes", va);
    if (owned && !frame_is_taken(w->frames, pa))
        return wrong(w, "live frame marked free", pa);
    w->covered += size / PAGE;
    return 1;
}

static int visit(struct walk *w, u64 pa, u64 base, int shift) {
    u64 index = (pa - w->first) / PAGE;
    if (pa % PAGE || index >= TABLES)
        return wrong(w, "outside table storage", pa);
    if (w->seen & (1ull << index))
        return wrong(w, "table visited twice", pa);
    if (!frame_is_taken(w->frames, pa))
        return wrong(w, "table marked free", pa);
    w->seen |= 1ull << index;
    for (u64 i = 0; i < 512; i++) {
        u64 e = tables[index][i], va = base | (i << shift);
        if (!e) continue;
        if (shift > 12 && (e & 3) == 3) {
            if (!visit(w, e & ~3ull, va, shift - 9)) return 0;
        } else if ((shift == 21 && (e & 3) == 1) ||
                   (shift == 12 && (e & 3) == 3)) {
            if (!leaf(w, va, e, 1ull << shift)) return 0;
        } else {
            return wrong(w, "invalid descriptor", va);
        }
    }
    return 1;
}

int frames_agree(const struct frames *f, const struct boot_info *boot,
                 struct text *why) {
    struct walk w = { .frames = f, .why = why, .first = physical(tables) };
    u64 root, low, tcr;
    __asm__ volatile("mrs %0,ttbr1_el1; mrs %1,ttbr0_el1; mrs %2,tcr_el1"
                     : "=r"(root), "=r"(low), "=r"(tcr));
    if (low || !(tcr & (1 << 7)) || root != boot->tables || root != w.first)
        return wrong(&w, "wrong translation roots", root);
    if (f->count != RAM_END / PAGE || f->seen_at != DIRECT ||
        (u64)f->taken != DIRECT + RAM)
        return wrong(&w, "wrong bitmap", (u64)f->taken);
    if (!visit(&w, root, 0xffff000000000000ull, 39)) return 0;

    /* The only permitted leaves are disjoint. Once all of them have
     * valid targets, their total size detects any absent page or block. */
    u64 direct = (RAM_END - RAM - BLOCK) / PAGE;
    if (board.kept) {
        direct -= BLOCK / PAGE;
        for (u64 p = board.kept; p < board.kept + BLOCK; p += PAGE)
            if (!frame_is_taken(f, p))
                return wrong(&w, "reserved page marked free", p);
    }
    u64 image = ((u64)__stack_top - IMAGE_BASE) / PAGE;
    if (w.covered != direct + image + 2 + 2 * board.cpus) {
        put(why, "arm walk: incomplete map (%llu pages)", w.covered);
        return 0;
    }
    u64 bitmap = ROUND_UP(f->count, PAGE * 8) / (PAGE * 8);
    for (u64 i = 0; i < bitmap; i++)
        if (!frame_is_taken(f, RAM + i * PAGE))
            return wrong(&w, "bitmap marked free", RAM + i * PAGE);
    for (u64 p = board.dt_block; p < board.dt_block + BLOCK; p += PAGE)
        if (!frame_is_taken(f, p)) return wrong(&w, "DTB marked free", p);
    u64 bundle = ROUND_UP(boot->bundle_bytes, PAGE) / PAGE;
    for (u64 i = 0; i < bundle; i++)
        if (!frame_is_taken(f, boot->bundle + i * PAGE))
            return wrong(&w, "program marked free", boot->bundle + i * PAGE);
    if (f->free != direct - image - bitmap - bundle)
        return wrong(&w, "wrong free count", f->free);
    log("virt: PL011=0x%llx DTB block=0x%llx image=%llu bitmap=%llu\n",
        board.uart, board.dt_block, image, bitmap);
    log("arm walk: root=0x%llx pages=%llu TTBR0=off guard=absent\n",
        root, w.covered);
    return 1;
}
