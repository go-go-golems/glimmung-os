/* system.c — what SQLite asks an operating system for: files, the time, chance
 * and rest. The files are in lib/store/files.c. */
#include "../../arch/x86_64/cpu.h"
#include "../../lib/store/files.h"
#include "store.h"

static int full_name(sqlite3_vfs *v, const char *name, int room, char *to) {
    sqlite3_snprintf(room, to, "%s", name);
    return SQLITE_OK;
}
/* It is only asked for a beginning, from which SQLite computes the rest. */
static int random_bytes(sqlite3_vfs *v, int n, char *to) {
    u64 x = ticks();
    for (int i = 0; i < n; i++) {
        x = (x ^ ticks()) * 0x2545f4914f6cdd1dull;
        to[i] = (char)(x >> 56);
    }
    return n;
}
static int pause_for(sqlite3_vfs *v, int microseconds) {
    rest((u64)microseconds * 1000);
    return microseconds;
}
/* milliseconds since the Julian day 0 */
static int time_of_day(sqlite3_vfs *v, sqlite3_int64 *to) {
    const u64 day_0 = 210866760000000ull; /* so many before 1970 */
    *to = (i64)(day_0 + now_since_1970() / MS);
    return SQLITE_OK;
}
static int last_error(sqlite3_vfs *v, int room, char *to) { return 0; }

static sqlite3_vfs files = {
    .iVersion = 2,
    .szOsFile = FILE_BYTES,
    .mxPathname = 64,
    .zName = "glimmung",
    .xOpen = files_open,
    .xDelete = files_delete,
    .xAccess = files_exist,
    .xFullPathname = full_name,
    .xRandomness = random_bytes,
    .xSleep = pause_for,
    .xGetLastError = last_error,
    .xCurrentTimeInt64 = time_of_day,
};

int sqlite3_os_init(void) { return sqlite3_vfs_register(&files, 1); }
int sqlite3_os_end(void) { return SQLITE_OK; }
