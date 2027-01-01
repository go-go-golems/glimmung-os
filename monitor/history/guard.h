/* guard.h — call something that we do not trust, and come back even if one of
 * its instructions fails. SQLite has 260,000 lines that we did not write. If it
 * fails, the history is lost, but not the monitor.
 *
 * This is for an instruction that fails, such as a write to an address that
 * does not exist. The processor then calls our trap handler, and we let it go
 * on at the end of guarded() instead of at that instruction. A mistake that
 * SQLite notices by itself, such as wrong SQL, is an ordinary return value. */
#pragma once
#include "../../arch/traps.h"

/* Calls work. 1 if it has returned, 0 if it has failed: then nothing in the
 * memory that it uses can be trusted any more. work must not call this again. */
int guarded(void (*work)(void));

/* For the trap handler (lib/kernel/faults.h): if somebody is guarded, changes
 * the registers so that guarded() returns 0, and returns 1. */
int guard_catches(struct trap *t);
