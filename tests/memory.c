/* memory.c — the loader's and the nucleus's memory code on the workstation.
 * A block of 64 MiB plays the machine's memory, from physical address 0 on.
 * The kernel in it is the real out/nucleus.elf, with real page tables. */
#include "../boot/image.h"
#include "../nucleus/memory/frames.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MEMORY = 64 << 20 };
static u8 *memory;
static struct image image;
static int failures;

static void check(int ok, const char *what) {
    printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
    failures += !ok;
}

static struct firmware_range range(u32 type, u64 start, u64 end) {
    return (struct firmware_range){ .type = type, .start = start,
                                    .pages = (end - start) / PAGE };
}

/* The memory as a loader leaves it. The firmware kept two parts for itself, and
 * the loader's part, from 32 MiB on, has the usual four things in it. */
static struct boot_info *machine_with(const struct boot_info *more) {
    memset(memory, 0xcc, MEMORY); /* whoever relies on zeros will notice */
    struct region r = { 32 << 20, 48 << 20, (u64)memory };
    const struct firmware_range map[] = {
        range(RANGE_BOOT_DATA, 0, 0xa0000),
        range(RANGE_FREE, 1 << 20, 32 << 20),
        range(RANGE_LOADER_DATA, 32 << 20, 48 << 20),
        range(RANGE_RUNTIME_DATA, 48 << 20, 50 << 20),
        range(RANGE_FREE, 50 << 20, MEMORY),
        range(11 /* device registers */, 0xfec00000, 0xfed00000),
    };
    struct boot_info draft = *more;
    draft.map = 60 << 20; /* where the loader had it before */
    draft.map_stride = 48; /* as real firmware does it: larger than ours */
    draft.map_bytes = COUNT(map) * 48;
    for (size_t i = 0; i < COUNT(map); i++)
        memcpy(memory + draft.map + i * 48, &map[i], sizeof map[i]);
    u64 record = place_kernel(&r, &image, &draft);
    if (!record) {
        puts("no room for the kernel");
        exit(1);
    }
    return at(&r, record);
}
static struct boot_info *machine(void) {
    return machine_with(&(struct boot_info){ 0 });
}

static void ordinary(void) {
    struct boot_info *boot = machine();
    struct frames f;
    check(!frames_start(&f, boot, (u64)memory), "the frames can be listed");
    char line[200] = "";
    struct text why = { line, sizeof line, 0 };
    check(frames_agree(&f, boot, &why), "list and page tables agree");
    /* 0xa0 + 0x1f00 + 0x1000 + 0xe00 pages are free; without address 0, one
     * page for the list itself, and what the loader has put down */
    u64 expected = 0xa0 + 0x1f00 + 0x1000 + 0xe00 - 1 - 1;
    for (u32 i = 0; i < boot->used_count; i++) expected -= boot->used[i].pages;
    check(boot->used_count == 4, "four ranges are in use");
    check(f.free == expected, "the number of free frames is right");

    static u8 seen[MEMORY / PAGE];
    memset(seen, 0, sizeof seen);
    u64 n = 0;
    int twice = 0, used = 0;
    for (u64 p; (p = frame_take(&f)); n++) {
        twice |= seen[p / PAGE]++;
        used |= p >= 48 << 20 && p < 50 << 20;
        for (u32 i = 0; i < boot->used_count; i++)
            used |= p >= boot->used[i].start &&
                    p < boot->used[i].start + boot->used[i].pages * PAGE;
    }
    check(n == expected && !f.free, "all of them can be taken");
    check(!twice, "none is handed out twice");
    check(!used, "none of them was in use");
    check(frame_give(&f, 1 << 20) && f.free == 1, "one can be given back");
    check(!frame_give(&f, 1 << 20) && f.free == 1, "but only once");
    check(frame_take(&f) == 1 << 20, "and then it is the next one");
    check(!frame_give(&f, 0) && !frame_give(&f, 1ull << 40),
          "addresses that are no frames are refused");
}

/* The list of used ranges without entry i */
static void one_is_missing(u32 i, const char *expected) {
    struct boot_info *boot = machine();
    boot->used[i] = boot->used[--boot->used_count];
    struct frames f;
    char line[200] = "", what[250];
    struct text why = { line, sizeof line, 0 };
    /* the page for the list is taken from the first free range, far away */
    int agree = !frames_start(&f, boot, (u64)memory) &&
                frames_agree(&f, boot, &why);
    snprintf(what, sizeof what, "missing entry %u: \"%s\"", i, line);
    check(!agree && strstr(line, expected), what);
}

static void strange_maps(void) {
    struct frames f;
    struct boot_info *boot = machine();
    boot->map_bytes = 0;
    check(frames_start(&f, boot, (u64)memory) != 0, "an empty map is refused");
    boot = machine();
    boot->map_stride = 0;
    check(frames_start(&f, boot, (u64)memory) != 0,
          "a map without a distance is refused");
    /* two entries for the same megabyte: free, and the firmware's */
    boot = machine();
    struct firmware_range *r = (void *)(memory + boot->map + 5 * 48);
    *r = range(RANGE_RUNTIME_CODE, 20 << 20, 21 << 20);
    frames_start(&f, boot, (u64)memory);
    check(frame_is_taken(&f, 20 << 20) && !frame_is_taken(&f, 21 << 20),
          "if two entries disagree, the frame is not handed out");
}

/* The physical address that the kernel's own tables show at DIRECT + p, or 0 */
static u64 shown(const struct boot_info *boot, u64 p) {
    u64 table = boot->tables, v = DIRECT + p;
    for (int shift = FIRST_SHIFT;; shift -= SHIFT_STEP) {
        u64 entry = ((u64 *)(memory + table))[v >> shift & 511];
        if (!(entry & PRESENT)) return 0;
        table = entry & ENTRY_ADDRESS;
        if (shift == LAST_SHIFT || entry & LARGE)
            return table | (v & ((1ull << shift) - 1));
    }
}

/* Two neighbours in the middle of free memory, and one across its beginning */
static void kept_back(void) {
    const struct boot_info more = {
        .used = { { (10 << 20) + 3 * PAGE, 512, USE_KEPT_BACK, 0 },
                  { (12 << 20) + 3 * PAGE, 5, USE_KEPT_BACK, 0 },
                  { (1 << 20) - PAGE, 2, USE_KEPT_BACK, 0 } },
        .used_count = 3
    };
    struct boot_info *boot = machine_with(&more);
    struct frames f;
    frames_start(&f, boot, (u64)memory);
    int handed_out = 0, seen = 0, hidden = 0;
    for (u64 p = PAGE; p < MEMORY; p += PAGE) {
        int kept = 0;
        for (int i = 0; i < 3; i++)
            kept |= p >= more.used[i].start &&
                    p < more.used[i].start + more.used[i].pages * PAGE;
        handed_out |= kept && !frame_is_taken(&f, p);
        seen |= kept && shown(boot, p);
        hidden |= !kept && (p < 0xa0000 || p >= 1 << 20) && shown(boot, p) != p;
    }
    check(!handed_out, "memory that is kept back is not handed out");
    check(!seen, "and does not appear in the kernel's page tables");
    check(!hidden, "all other memory does");
}

int main(void) {
    static u8 file[1 << 20];
    FILE *in = fopen("out/card/nucleus.elf", "rb");
    size_t bytes = in ? fread(file, 1, sizeof file, in) : 0;
    const char *wrong = image_check(&image, file, bytes);
    if (wrong) return printf("out/card/nucleus.elf: %s\n", wrong), 1;
    memory = aligned_alloc(LARGE_PAGE, MEMORY);
    ordinary();
    one_is_missing(0, "a part of the kernel");
    one_is_missing(1, "the kernel's stack");
    one_is_missing(2, "the boot record");
    one_is_missing(3, "a page table");
    strange_maps();
    kept_back();
    return failures != 0;
}
