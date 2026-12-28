/* marks.c — does the monitor find its part on a card, and does it refuse every
 * card that is damaged or not ours? With the real card.c, on an image that
 * tools/make-card has made. The image is only read: the damage is in memory.
 *
 *   marks IMAGE */
#include "../monitor/history/card.h"
#include "../monitor/usb/storage.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int file, failures;
static u64 blocks, damage_at, last_written;
static u32 damage_bytes;
static u8 damage[PAGE];

u64 storage_blocks(void) { return blocks; }
u32 storage_sector(void) { return 512; }
int storage_read(u64 block, u32 n, void *to) {
    if (pread(file, to, n * PAGE, (off_t)(block * PAGE)) != (ssize_t)(n * PAGE))
        return 0;
    for (u32 i = 0; i < damage_bytes; i++) {
        u64 at = damage_at + i - block * PAGE;
        if (at < n * PAGE) ((u8 *)to)[at] = damage[i];
    }
    return 1;
}
int storage_write(u64 block, u32 n, const void *from) {
    last_written = block + n - 1;
    return 1;
}
int storage_flush(void) { return 1; }

static void check(int good, const char *what) {
    printf("%s  %s\n", good ? "ok    " : "FAILED", what);
    failures += !good;
}
/* puts these bytes there, and asks */
static void refused(const char *what, u64 at, const void *bytes, u32 n) {
    damage_at = at;
    damage_bytes = n;
    memcpy(damage, bytes, n);
    const char *why = card_find();
    static u8 page[PAGE];
    printf("%s  %s: %s\n", why && !card_write(1, 1, page) ? "ok    " : "FAILED",
           what, why ? why : "accepted");
    failures += !why;
    damage_bytes = 0;
}

/* The list of parts with one of them changed, and with the right checksums, as
 * another program would write it. */
static void changed_list(const char *what, u32 entry, u32 field, u64 value) {
    static u8 table[PAGE * 8];
    storage_read(0, 8, table);
    u8 *header = table + 512, *list = table + 1024;
    memcpy(list + entry * 128 + field, &value, 8);
    u32 sum = crc32(list, 128 * 128);
    memcpy(header + 88, &sum, 4);
    memset(header + 16, 0, 4);
    sum = crc32(header, 92);
    memcpy(header + 16, &sum, 4);
    memset(damage, 0, sizeof damage);
    refused(what, 512, header, 2048);
}

int main(int count, char **words) {
    static u8 page[STORAGE_MOST * PAGE];
    const u64 GIB = 1 << 30, PART = GIB + (1 << 20), SECTORS = PART / 512;
    file = open(words[1], O_RDONLY);
    blocks = (u64)lseek(file, 0, SEEK_END) / PAGE;
    const char *why = card_find();
    check(!why && card_blocks() == 8 * GIB / PAGE, why ? why : "8 GiB of ours");
    check(card_write(1, 1, page) && last_written == PART / PAGE + 1 &&
              card_write(card_blocks() - 2, 2, page) &&
              last_written == (PART + 8 * GIB) / PAGE - 1,
          "the first and the last block that may be written");
    last_written = 0;
    check(!card_write(0, 1, page) && !card_write(card_blocks(), 1, page) &&
              !card_write(card_blocks() - 1, 2, page) &&
              !card_write(~0ull, 2, page) && !card_write(5, 0, page) &&
              !last_written,
          "not the mark, and nothing outside");

    const u8 zeros[PAGE] = { 0 }, ones[4] = { 255, 255, 255, 255 };
    refused("no table", 512, zeros, 512);
    refused("a damaged table", 512 + 40, ones, 1);
    refused("a damaged list", 1024 + 128 + 32, ones, 1);
    refused("the mark is erased", PART, zeros, PAGE);
    refused("one byte of the mark", PART + 20, ones, 1);
    static const char devloop[1024] = "GLIMMUNG CARD 1\n";
    refused("devloop's card", 0, devloop, sizeof devloop);
    puts("and with right checksums:");
    changed_list("ours begins inside of the first", 1, 32, SECTORS - 8);
    changed_list("ours ends behind the card", 1, 40, blocks * 8);
    changed_list("ours is one block shorter", 1, 40, SECTORS + 16 * GIB / 1024 - 9);
    changed_list("ours has another number", 1, 16, 12345);
    changed_list("ours is of another kind", 1, 0, 12345);
    check(!card_find(), "and the card as it was");
    return failures != 0;
}
