/* crash.h — the record of a crash. A kernel fills it in and stores it in
 * the firmware's memory for settings, where it survives the restart. The loader
 * finds it at the next start. Both print it with the same function. */
#pragma once
#include "../arch/traps.h"

#define CRASH_MAGIC 0x48535243474d4c47ull /* "GLMGCRSH" */
enum {
    CRASH_VERSION = 2,
    CRASH_CALLERS = 8,
    CRASHES_ALLOWED = 3 /* in a row; then the loader starts nothing */
};

struct crash {
    u64 magic;
    u32 version, checksum; /* CRC-32 of everything, with 0 in this place */

    char kernel[8]; /* "nucleus" or "monitor" */
    u8 build[20];
    u32 in_a_row; /* this one and those directly before it */
    u64 boot_number, milliseconds;

    struct trap registers;
    u64 fault_address;
    u64 callers[CRASH_CALLERS]; /* 0: no more */

    char last_words[200]; /* the end of the log before the crash */
};
/* A firmware has little room, and some have a limit for one variable. Without the
 * registers, whose number depends on the processor: */
_Static_assert(sizeof(struct crash) - sizeof(struct trap) <= 336,
               "the record stays small");

void crash_seal(struct crash *c);           /* sets the checksum */
int crash_is_whole(const struct crash *c);  /* 1 if the checksum fits */

/* The record as lines of text. Each begins with who, the speaker. */
void crash_text(struct text *t, const struct crash *c, const char *who);

/* ---- the firmware's variables: names, and an owner's number that we made up
 * with uuidgen, so that nobody else's variable has the same name ---- */
#define CRASH_VARIABLE L"GlimmungCrash"
#define BOOTS_VARIABLE L"GlimmungBoots"
#define GLIMMUNG_ID \
    { 0x5b454e1a, 0x5adf, 0x4bd5, \
      { 0x98, 0x74, 0x89, 0xd7, 0x52, 0x5a, 0xd9, 0x23 } }
