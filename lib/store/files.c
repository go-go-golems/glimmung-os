/* files.c — see files.h. A port of devloop's user/db/vfs.c at dd3cf2d, where it
 * has survived 20,000 losses of power. SQLite asks for files through a table of
 * functions (https://sqlite.org/vfs.html). We have none, but we have blocks,
 * and divide them in this way:
 *
 *   block 0           the mark (lib/usb/part.c). Never written
 *   blocks 1 and 2    the size of the database, two copies written in turn
 *   from block 3 on   the log
 *   after the log     the database, to the end
 *
 * After every change here run tests/run.sh powercut. */
#include "files.h"
#include "card.h"

enum { LOG_FIRST = 3 };

/* ---- the size of the database ---- */
struct size {
    char magic[8]; /* "GLMSIZE1" */
    u64 number, bytes;
    u32 checksum;
};
static struct size size; /* the newest one */
static i64 database_bytes, log_bytes; /* as SQLite sees them now */
static u8 one_block[PAGE];

/* A copy that cannot be read is a failure. To go on without it could mean to
 * take an old size, and SQLite would write over the data behind it. */
static int read_size(void) {
    size = (struct size){ .number = 0 };
    for (u64 k = 1; k <= 2; k++) {
        struct size s;
        if (!card_read(k, 1, one_block)) return 0;
        memcpy(&s, one_block, sizeof s);
        if (!memcmp(s.magic, "GLMSIZE1", 8) && s.number > size.number &&
            s.checksum == crc32(&s, offsetof(struct size, checksum)))
            size = s;
    }
    database_bytes = (i64)size.bytes;
    return 1;
}

static int write_size(void) {
    memcpy(size.magic, "GLMSIZE1", 8);
    size.number++;
    size.bytes = (u64)database_bytes;
    size.checksum = crc32(&size, offsetof(struct size, checksum));
    memset(one_block, 0, PAGE);
    memcpy(one_block, &size, sizeof size);
    return card_write(1 + size.number % 2, 1, one_block);
}

/* ---- an area of blocks, read and written at any byte ----
 *
 * What SQLite writes waits here until it asks for a flush, because only then it
 * has to be safe. SQLite writes a page of its log as 24 and 4096 bytes, so
 * otherwise each block would be written two or three times. */
enum { MOST = 64 };
struct area {
    u64 first, blocks;
    u64 at; /* what waits: blocks at ... at + MOST - 1 */
    u8 have[MOST], changed[MOST];
    u8 waiting[MOST][PAGE];
    /* What was read last. Each question to a card takes longer than the bytes
     * of eight blocks. So whoever reads block after block gets more of them at
     * once: 4, then 16, then 64. */
    u64 from, next; /* next: the one behind the last that was wanted */
    u32 count, ahead;
    u8 seen[MOST][PAGE];
};
static struct area log_area, database_area;

static int put_out(struct area *a) {
    for (u32 i = 0; i < MOST; i++) {
        u32 n = 0;
        while (i + n < MOST && a->changed[i + n]) a->changed[i + n++] = 0;
        if (n && !card_write(a->first + a->at + i, n, a->waiting[i])) return 0;
        i += n;
    }
    return 1;
}

static const u8 *waits(const struct area *a, u64 k) {
    u64 i = k - a->at;
    return i < MOST && a->have[i] ? a->waiting[i] : 0;
}

/* Block k of a file with so many bytes, or 0. wanted: so many will be. */
static const u8 *block(struct area *a, u64 k, u64 wanted, i64 bytes) {
    const u8 *here = waits(a, k);
    /* the same one again, or one of the four behind it, is still in a row */
    if (k + 1 - a->next > 4) a->ahead = 1;
    a->next = k + 1;
    if (here) return here;
    if (k - a->from < a->count) return a->seen[k - a->from];
    u64 end = MIN(ROUND_UP((u64)bytes, PAGE) / PAGE, a->blocks);
    u32 n = 1;
    if (a->ahead > wanted) wanted = a->ahead;
    a->ahead = MIN(a->ahead * 4, MOST);
    /* what waits is newer than what is on the card */
    while (n < wanted && n < MOST && k + n < end && !waits(a, k + n)) n++;
    a->count = 0;
    if (!card_read(a->first + k, n, a->seen)) return 0;
    a->from = k;
    a->count = n;
    return a->seen[0];
}

static int read_area(struct area *a, u8 *to, i64 n, i64 from, i64 bytes) {
    while (n > 0) {
        u64 k = (u64)from / PAGE, skip = (u64)from % PAGE;
        i64 some = MIN((i64)(PAGE - skip), n);
        if (k >= a->blocks) return 0;
        const u8 *b = block(a, k, ROUND_UP(skip + (u64)n, PAGE) / PAGE, bytes);
        if (!b) return 0;
        memcpy(to, b + skip, (u64)some);
        to += some, from += some, n -= some;
    }
    return 1;
}

static int write_area(struct area *a, const u8 *from, i64 n, i64 to,
                      i64 bytes) {
    while (n > 0) {
        u64 k = (u64)to / PAGE, skip = (u64)to % PAGE;
        i64 some = MIN((i64)(PAGE - skip), n);
        if (k >= a->blocks) return 0;
        if (k - a->at >= MOST) {
            if (!put_out(a)) return 0;
            memset(a->have, 0, MOST);
            a->at = k;
        }
        u64 i = k - a->at;
        if (some < PAGE && !a->have[i]) {
            /* The rest of this block has to stay as it is. But behind the end
             * of the file there is nothing to keep. */
            if ((i64)k * PAGE >= bytes)
                memset(a->waiting[i], 0, PAGE);
            else if (!card_read(a->first + k, 1, a->waiting[i]))
                return 0;
        }
        if (k - a->from < a->count) a->count = 0;
        memcpy(a->waiting[i] + skip, from, (u64)some);
        a->have[i] = a->changed[i] = 1;
        from += some, to += some, n -= some;
    }
    return 1;
}

/* ---- the kinds of files ----
 *
 * Before the database has a log, SQLite keeps an ordinary journal for its first
 * change. That one is in memory. */
struct file {
    sqlite3_file base;
    enum { DATABASE, LOG, IN_MEMORY } kind;
    u8 *memory;
    i64 bytes, room;
};
_Static_assert(sizeof(struct file) <= FILE_BYTES,
               "whoever registers them says the size");

static i64 *bytes_of(struct file *f) {
    return f->kind == DATABASE ? &database_bytes
           : f->kind == LOG    ? &log_bytes
                               : &f->bytes;
}
static struct area *area_of(const struct file *f) {
    return f->kind == DATABASE ? &database_area : &log_area;
}

static int close_file(sqlite3_file *file) {
    struct file *f = (struct file *)file;
    if (f->kind == IN_MEMORY) sqlite3_free(f->memory);
    return SQLITE_OK;
}

static int read_file(sqlite3_file *file, void *to, int n, sqlite3_int64 from) {
    struct file *f = (struct file *)file;
    i64 bytes = *bytes_of(f);
    i64 there = from >= bytes ? 0 : MIN(bytes - from, n);
    if (f->kind == IN_MEMORY)
        memcpy(to, f->memory + from, (u64)there);
    else if (!read_area(area_of(f), to, there, from, bytes))
        return SQLITE_IOERR_READ;
    if (there == n) return SQLITE_OK;
    /* SQLite wants zeros for what is missing */
    memset((u8 *)to + there, 0, (u64)(n - there));
    return SQLITE_IOERR_SHORT_READ;
}

static int write_file(sqlite3_file *file, const void *from, int n,
                      sqlite3_int64 to) {
    struct file *f = (struct file *)file;
    i64 *bytes = bytes_of(f), end = to + n;
    if (f->kind == IN_MEMORY) {
        if (end > f->room) {
            u8 *more = sqlite3_realloc64(f->memory, (u64)end * 2);
            if (!more) return SQLITE_FULL;
            memset(more + f->room, 0, (u64)(end * 2 - f->room));
            f->memory = more;
            f->room = end * 2;
        }
        memcpy(f->memory + to, from, (u64)n);
    } else if (end > (i64)area_of(f)->blocks * PAGE)
        return SQLITE_FULL;
    else if (!write_area(area_of(f), from, n, to, *bytes))
        return SQLITE_IOERR_WRITE;
    if (end > *bytes) *bytes = end;
    return SQLITE_OK;
}

static int cut_file(sqlite3_file *file, sqlite3_int64 n) {
    static const u8 zeros[PAGE];
    struct file *f = (struct file *)file;
    i64 *bytes = bytes_of(f);
    if (n < *bytes) *bytes = n;
    if (f->kind == LOG && !n && !write_area(&log_area, zeros, PAGE, 0, 0))
        return SQLITE_IOERR_TRUNCATE;
    return SQLITE_OK;
}

static int sync_file(sqlite3_file *file, int how) {
    struct file *f = (struct file *)file;
    if (f->kind == IN_MEMORY) return SQLITE_OK;
    if (!put_out(area_of(f))) return SQLITE_IOERR_FSYNC;
    /* The size goes out together with the data and may arrive before them.
     * SQLite expects that of every file system (atomiccommit.html, section 2),
     * and the log still has everything. Only the very first page is in no log.
     * Until it is safe, the size stays 0, and there is no database. */
    if (f->kind == DATABASE && (u64)database_bytes != size.bytes &&
        ((!size.bytes && !card_flush()) || !write_size()))
        return SQLITE_IOERR_FSYNC;
    return card_flush() ? SQLITE_OK : SQLITE_IOERR_FSYNC;
}

static int file_bytes(sqlite3_file *file, sqlite3_int64 *n) {
    *n = *bytes_of((struct file *)file);
    return SQLITE_OK;
}

/* nobody else opens these files */
static int lock(sqlite3_file *f, int how) { return SQLITE_OK; }
static int is_locked(sqlite3_file *f, int *yes) {
    *yes = 0;
    return SQLITE_OK;
}
static int control(sqlite3_file *f, int what, void *more) {
    return SQLITE_NOTFOUND;
}
/* a loss of power can damage a whole block, and we promise nothing else */
static int sector(sqlite3_file *f) { return PAGE; }
static int promises(sqlite3_file *f) { return 0; }

static const sqlite3_io_methods methods = {
    .iVersion = 1,        .xClose = close_file,
    .xRead = read_file,   .xWrite = write_file,
    .xTruncate = cut_file, .xSync = sync_file,
    .xFileSize = file_bytes, .xLock = lock,
    .xUnlock = lock,      .xCheckReservedLock = is_locked,
    .xFileControl = control, .xSectorSize = sector,
    .xDeviceCharacteristics = promises,
};

/* ---- their names ---- */
int files_open(sqlite3_vfs *v, const char *name, sqlite3_file *file, int flags,
               int *out) {
    struct file *f = (struct file *)file;
    *f = (struct file){ .base.pMethods = &methods,
                        .kind = flags & SQLITE_OPEN_MAIN_DB ? DATABASE
                                : flags & SQLITE_OPEN_WAL   ? LOG
                                                            : IN_MEMORY };
    if (f->kind != IN_MEMORY && !database_area.blocks) {
        f->base.pMethods = 0;
        return SQLITE_CANTOPEN;
    }
    if (out) *out = flags;
    return SQLITE_OK;
}

/* a log begins with one of two numbers. 1, 0, or -1: it cannot be read */
static int log_is_there(void) {
    u8 b[4];
    if (!read_area(&log_area, b, 4, 0, PAGE)) return -1;
    return b[0] == 0x37 && b[1] == 0x7f && b[2] == 6 && (b[3] & ~1) == 0x82;
}

int files_delete(sqlite3_vfs *v, const char *name, int sync) {
    static const u8 zeros[PAGE];
    if (!same_text(name, "card-wal")) return SQLITE_OK;
    log_bytes = 0;
    memset(log_area.have, 0, MOST);
    memset(log_area.changed, 0, MOST);
    log_area.count = 0;
    return card_write(LOG_FIRST, 1, zeros) && (!sync || card_flush())
               ? SQLITE_OK
               : SQLITE_IOERR_DELETE;
}

/* A "yes" for any other name would make SQLite open a journal that nobody has
 * written. */
int files_exist(sqlite3_vfs *v, const char *name, int what, int *yes) {
    int there = same_text(name, "card-wal") ? log_is_there()
                                            : same_text(name, "card") &&
                                                  database_bytes > 0;
    *yes = there > 0;
    return there < 0 ? SQLITE_IOERR_ACCESS : SQLITE_OK;
}

u64 files_room(void) { return database_area.blocks; }

int files_start(u64 blocks, u64 log) {
    memset(&log_area, 0, sizeof log_area);
    memset(&database_area, 0, sizeof database_area);
    if (blocks < LOG_FIRST + 2 * log) return 0;
    log_area.first = LOG_FIRST;
    log_area.blocks = log;
    int there = read_size() ? log_is_there() : -1;
    /* Nobody has written down how long the log is. All of its area is a safe
     * answer, because SQLite stops at the first page whose checksum is wrong.
     * */
    log_bytes = there > 0 ? (i64)log * PAGE : 0;
    if (there < 0) return 0;
    database_area.first = LOG_FIRST + log;
    database_area.blocks = blocks - database_area.first;
    return 1;
}
