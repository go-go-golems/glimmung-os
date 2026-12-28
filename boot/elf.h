/* elf.h — the format of a kernel's file: ELF, for 64 bits. The parts are what
 * has to be in memory. The sections say what else is in the file, for example
 * the names. */
#pragma once
#include "../lib/base/base.h"

struct elf {
    u8 magic[4], class, order, version, padding[9];
    u16 type, machine;
    u32 file_version;
    u64 entry, parts, sections;
    u32 flags;
    u16 size, part_size, part_count, section_size, section_count, names;
};

struct part {
    u32 type, flags;
    u64 offset, virtual, physical, in_file, in_memory, alignment;
};
enum { PART_LOAD = 1, PART_RUN = 1, PART_WRITE = 2 };

struct section {
    u32 name, type;
    u64 flags, address, offset, bytes;
    u32 link, info; /* for symbols, link is the section with their names */
    u64 alignment, entry_bytes;
};
enum { SECTION_SYMBOLS = 2, SECTION_RUN = 4 }; /* a type, and a flag */

struct symbol {
    u32 name; /* where its text begins */
    u8 info, other;
    u16 section; /* 0: it is used here but not defined */
    u64 value, size;
};
enum { SYMBOL_NOTHING, SYMBOL_VARIABLE, SYMBOL_FUNCTION }; /* info & 15 */
