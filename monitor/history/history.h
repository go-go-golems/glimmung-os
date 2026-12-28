/* history.h — what every run of the nucleus did, in an SQLite database in the
 * monitor's memory. A run begins when a nucleus starts and ends when another
 * one takes its place. The tables are in history.c.
 *
 * If something goes wrong in here, the monitor goes on without a history. */
#pragma once
#include "../nucleus.h"

/* Takes almost all memory that r has left. */
void history_start(const struct boot_info *boot, struct nucleus *nucleus,
                   struct region *r);

/* The nucleus has been started with these settings. */
void history_run_begins(const char *settings);
/* Nobody writes into the nucleus's memory any more, but it is still there. */
void history_run_ends(void);
/* Writes down where each processor stands: the nucleus is held or crashed. */
void history_places(void);
void history_run_crashed(void);

/* From the monitor's loop: copies new events, and removes the oldest ones when
 * there is little room left. */
void history_look(void);

/* As JSON: which run this is, how full the database is, or why there is none */
void history_describe(struct text *t);

/* ---- for the other files in this folder ---- */
struct sqlite3;
/* Calls work with the database, or does nothing and returns 0 if there is none.
 * Also 0 if work has failed; then the database is a new, empty one. */
int history_with(void (*work)(struct sqlite3 *db));
/* The database as a file: the room that it has, and what it takes of it. */
struct file_in_memory {
    u8 *file, *copy; /* copy has as much room, for whoever needs it */
    u64 bytes, room;
};
struct file_in_memory history_file(void);
/* nanoseconds since the loader began */
u64 history_ns(u64 ticks);

/* These are for use inside of history_with(). The first two run statements of
 * ours, and return 1 if that worked; history_says() also compares the first
 * value of the answer. history_number() returns it, or -1. */
int history_do(const char *statements);
int history_says(const char *statement, const char *text);
i64 history_number(const char *statement);
/* the same tables in another database, and the view "differences" */
enum { HISTORY_FORM = 2 }; /* changes with the tables */
int history_make_tables(const char *database);
int history_make_differences(const char *database);
/* If that database has used 90 % of its pages: removes some of the oldest
 * events, but not the last end of a run as long as there are others. 1 if it
 * has removed something. */
int history_thin(const char *database, u64 pages, u32 end);
/* the first run since the machine was started, and its new number */
u64 history_first_run(void);
int history_renumber(u64 more);
u64 history_millisecond(void); /* in ticks */

/* adds the tables of live.c to the database. An SQLite error number. */
int live_start(struct sqlite3 *db, struct nucleus *nucleus);
/* system.c: how SQLite asks for the time */
void system_start(const struct boot_info *boot);
/* sql.c: what somebody else's statement may do */
int sql_start(struct sqlite3 *db, u64 ticks_per_ms);
