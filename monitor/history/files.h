/* files.h — SQLite's files on the numbered blocks of card.h. There are two: the
 * database "card" and its log "card-wal". */
#pragma once
#include "../../out/sqlite/sqlite3.h"
#include "../../lib/base/base.h"

/* Looks at the blocks afresh. Call it before the database is opened. log: how
 * many blocks the log gets. 0 if they cannot be read. */
enum { FILES_LOG = 4096 };
int files_start(u64 blocks, u64 log);
u64 files_room(void); /* so many blocks can the database have */

/* for system.c */
enum { FILE_BYTES = 64 };
int files_open(sqlite3_vfs *, const char *, sqlite3_file *, int, int *);
int files_delete(sqlite3_vfs *, const char *, int);
int files_exist(sqlite3_vfs *, const char *, int, int *);
