/* system.c — what SQLite asks an operating system for: files, the time, chance
 * and rest. We have no files yet. */
#include "../../arch/x86_64/cpu.h"
#include "../../out/sqlite/sqlite3.h"
#include "history.h"

static const struct boot_info *boot;

void system_start(const struct boot_info *b) { boot = b; }

static int open_file(sqlite3_vfs *v, const char *name, sqlite3_file *f,
                     int flags, int *out) {
    f->pMethods = 0;
    return SQLITE_CANTOPEN;
}
static int delete_file(sqlite3_vfs *v, const char *name, int sync) {
    return SQLITE_OK;
}
static int file_exists(sqlite3_vfs *v, const char *name, int what, int *yes) {
    *yes = 0;
    return SQLITE_OK;
}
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

static int rest(sqlite3_vfs *v, int microseconds) {
    wait_ticks((u64)microseconds * boot->ticks_per_ms / 1000);
    return microseconds;
}

/* milliseconds since the Julian day 0 */
static int time_of_day(sqlite3_vfs *v, sqlite3_int64 *now) {
    const u64 day_0 = 210866760000000ull; /* so many before 1970 */
    *now = (i64)(day_0 + boot->clock * 1000 +
                 history_ns(ticks()) / 1000000);
    return SQLITE_OK;
}

static int last_error(sqlite3_vfs *v, int room, char *to) { return 0; }

static sqlite3_vfs files = {
    .iVersion = 2,
    .szOsFile = sizeof(sqlite3_file),
    .mxPathname = 64,
    .zName = "glimmung",
    .xOpen = open_file,
    .xDelete = delete_file,
    .xAccess = file_exists,
    .xFullPathname = full_name,
    .xRandomness = random_bytes,
    .xSleep = rest,
    .xGetLastError = last_error,
    .xCurrentTimeInt64 = time_of_day,
};

int sqlite3_os_init(void) { return sqlite3_vfs_register(&files, 1); }
int sqlite3_os_end(void) { return SQLITE_OK; }
