/* bundle.h — programs and texts for them in one file, as tools/bundle.py writes
 * it, and the parts of one program. Everything in here comes from outside and
 * is checked before it is used. The nucleus needs it for the first program, and
 * that one for all others. */
#pragma once
#include "../base/base.h"

struct bundle_entry {
    char name[24]; /* ends with a 0 */
    u64 offset, bytes;
};
struct bundle {
    char magic[8]; /* "GLIMPROG" */
    u64 count;
    struct bundle_entry entries[];
};
/* File number i, or 0: there are fewer, or the file is damaged. */
const struct bundle_entry *bundle_at(const void *file, u64 bytes, u64 i);

/* A part of a program that has to be in memory: bytes in_file from there, and
 * then zeros up to in_memory. */
struct program_part {
    u64 address, in_memory, in_file;
    const u8 *from;
    int may_write, may_run;
};
/* 0 if this is a program for the addresses below end, or what is wrong. */
const char *program_check(const void *file, u64 bytes, u64 end, u64 *entry);
/* Part number i of a checked program. 0: there are no more. */
int program_part(const void *file, int i, struct program_part *part);
