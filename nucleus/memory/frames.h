/* frames.h — which pages of physical memory are free. A page of physical
 * memory is called a frame, to tell it from the virtual pages that show it.
 *
 * One bit for each frame says whether it is taken. Whatever the firmware's map
 * does not call free is taken, and so is everything in the boot record's list
 * of used ranges. */
#pragma once
#include "../../boot/bootinfo.h"

struct frames {
    u64 *taken; /* bit f % 64 of word f / 64 belongs to the frame at f * 4096 */
    u64 count, free;
    u64 next_word; /* where the search for a free frame goes on */
    u64 seen_at;   /* add this to a physical address to read or write there */
};
extern struct frames the_frames;

/* Reads the record's memory map and list. 0, or what is wrong with them. */
const char *frames_start(struct frames *f, const struct boot_info *boot,
                         u64 seen_at);

/* Compares the result with something that does not come from the list: the page
 * tables that this kernel runs with. All its tables, its code, its data and its
 * stack must be taken. Writes the first contradiction into why and returns 0,
 * or 1 if there is none. */
int frames_agree(const struct frames *f, const struct boot_info *boot,
                 struct text *why);

/* The physical address of a frame that nobody else has, or 0: none is left.
 * Its contents are whatever they were. */
u64 frame_take(struct frames *f);
/* The first of n frames that lie together, at a multiple of their size, or 0. n is a
 * power of 2. For tables of devices, which are larger than a page. */
u64 frames_take(struct frames *f, u64 n);
/* 0 if this frame is not taken: then somebody gave it back twice. */
int frame_give(struct frames *f, u64 physical);
int frame_is_taken(const struct frames *f, u64 physical);
