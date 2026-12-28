/* guard.h — call something that we do not trust, and come back even if one of
 * its instructions fails. SQLite has 260,000 lines that we did not write. If it
 * fails, the history is lost, but not the monitor. */
#pragma once
#include "../../arch/x86_64/traps.h"

/* Calls work. 1 if it has returned, 0 if it has failed: then nothing in the
 * memory that it uses can be trusted any more. work must not call this again. */
int guarded(void (*work)(void));

/* For the trap handler (lib/kernel/faults.h): if somebody is guarded, changes
 * the registers so that guarded() returns 0, and returns 1. */
int guard_catches(struct trap *t);
