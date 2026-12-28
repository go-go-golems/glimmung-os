/* memory.c — the loader's and the nucleus's memory code on the workstation.
 * A block of 64 MiB plays the machine's memory, from physical address 0 on.
 * The kernel in it is the real out/nucleus.elf, with real page tables. */
#include "../boot/image.h"
#include "../nucleus/memory/frames.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MEMORY = 64 << 20, TABLES = 200 };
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
 * the loader's part, from 32 MiB on, has the usual five things in it. */
static struct boot_info *machine(void) {
    memset(memory, 0xcc, MEMORY); /* whoever relies on zeros will notice */
    struct region r = { 32 << 20, 48 << 20, (u64)memory };
    u64 record = take_pages(&r, 2), stack = take_pages(&r, STACK_PAGES);
    u64 copy = image_copy(&image, &r);
    struct region tables = { take_pages(&r, TABLES), 0, (u64)memory };
    tables.end = tables.next + TABLES * PAGE;

    struct boot_info *boot = at(&r, record);
    boot->map = record + PAGE;
    boot->map_stride = 48; /* as real firmware does it: larger than ours */
    struct firmware_range map[] = {
        range(RANGE_BOOT_DATA, 0, 0xa0000),
        range(RANGE_FREE, 1 << 20, 32 << 20),
        range(RANGE_LOADER_DATA, 32 << 20, 48 << 20),
        range(RANGE_RUNTIME_DATA, 48 << 20, 50 << 20),
        range(RANGE_FREE, 50 << 20, MEMORY),
        range(11 /* device registers */, 0xfec00000, 0xfed00000),
    };
    for (size_t i = 0; i < COUNT(map); i++)
        memcpy(at(&r, boot->map + i * 48), &map[i], sizeof map[i]);
    boot->map_bytes = sizeof map / sizeof *map * 48;
    const struct used_range used[] = {
        { copy, image.pages, USE_IMAGE, 0 },
        { stack, STACK_PAGES, USE_STACK, 0 },
        { tables.next, TABLES, USE_TABLES, 0 },
        { record, 2, USE_RECORD, 0 },
    };
    boot->used_count = COUNT(used);
    memcpy(boot->used, used, sizeof used);
    if (!build_tables(boot, &tables, &image, copy, stack)) {
        puts("no room for page tables");
        exit(1);
    }
    return boot;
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
    u64 expected = 0xa0 + 0x1f00 + 0x1000 + 0xe00 - 1 - 1 - image.pages -
                   STACK_PAGES - TABLES - 2;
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
    /* somebody else's memory in the middle of a free range */
    boot = machine();
    boot->used[boot->used_count++] =
        (struct used_range){ 10 << 20, 512, USE_KEPT_BACK, 0 };
    frames_start(&f, boot, (u64)memory);
    check(frame_is_taken(&f, 10 << 20) && frame_is_taken(&f, (12 << 20) - 1) &&
              !frame_is_taken(&f, 12 << 20),
          "memory that is kept back is not handed out");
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
    one_is_missing(2, "a page table");
    one_is_missing(3, "the boot record");
    strange_maps();
    return failures != 0;
}
