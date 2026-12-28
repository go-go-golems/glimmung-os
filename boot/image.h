/* image.h — turn a kernel's file into a kernel that can run: check the file,
 * copy its parts into memory and build its first page tables. The UEFI loader
 * uses it for the first kernel, and the monitor for the nucleus.
 *
 * It works in a region of memory that the caller provides, and takes pages
 * from it one after the other. It never gives one back. */
#pragma once
#include "../arch/x86_64/paging.h"
#include "bootinfo.h"

struct region {
    u64 next, end; /* physical addresses */
    u64 seen_at;   /* add this to a physical address to read or write there */
};

/* n pages filled with 0, or 0 if the region has too few left */
u64 take_pages(struct region *r, u64 n);
static inline void *at(const struct region *r, u64 physical) {
    return (void *)(r->seen_at + physical);
}

struct image {
    const u8 *file;
    size_t bytes;
    u64 start, pages; /* in virtual memory */
    u64 entry;
};

/* 0 if file holds a kernel we can start, otherwise what is wrong with it */
const char *image_check(struct image *image, const void *file, size_t bytes);
/* What the file has for this address of the image, or 0: not so many bytes. */
const void *image_at(const struct image *image, u64 address, u64 bytes);
/* Copies the image into pages of r. Their address, or 0: there is no room. */
u64 image_copy(const struct image *image, struct region *r);

/* Makes bytes bytes from virtual address v on show the memory at physical
 * address p. All three are multiples of 4096. The rights are MAP_WRITE,
 * MAP_NO_RUN and MAP_DEVICE. 0: r has no page left. */
int map(struct region *r, u64 root, u64 v, u64 p, u64 bytes, u64 rights);
/* Maps the parts of the image, each with the rights that its file asks for. */
int map_image(struct region *r, u64 root, const struct image *image,
              u64 copied_to);

/* Puts a kernel into r with everything that its first instruction needs: its
 * image, a stack, a boot record and the page tables. The caller has written
 * into *draft what it knows. The memory map, the settings and the bundle are
 * copied from where the draft says they are. Memory that the draft lists as
 * kept back does not appear in the kernel's own page tables. Returns the
 * physical address of the finished record, or 0: r is too small. */
u64 place_kernel(struct region *r, const struct image *image,
                 const struct boot_info *draft);
/* The map may be read once more into the finished record, because it is copied
 * into this much room more than it needs. */
enum { MAP_SPARE = PAGE };
