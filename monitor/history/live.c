/* live.c — tables that are not stored anywhere. SQLite asks functions of ours
 * for their rows, and they look into the memory of the nucleus
 * (https://sqlite.org/vtab.html). If it runs meanwhile, the first and the last
 * row are from different moments. */
#include "../../boot/symbols.h"
#include "../../nucleus/execution/process.h"
#include "../../nucleus/ipc/endpoint.h"
#include "../../nucleus/memory/frames.h"
#include "../../out/sqlite/sqlite3.h"
#include "../look.h"
#include "history.h"

static struct nucleus *nucleus;

/* where SQLite is in a table: at row number n */
struct place {
    sqlite3_vtab_cursor base;
    u64 n, rows;
    /* frames: the nucleus's list, and the part of it that we have copied */
    struct frames frames;
    u64 words[64], first_word;
    int copied;
    /* and what this frame is used for, which is the same up to this one */
    const char *use;
    u64 same_until;
};

static void put_text(sqlite3_context *c, const char *text) {
    if (text)
        sqlite3_result_text(c, text, -1, SQLITE_TRANSIENT);
    else
        sqlite3_result_null(c);
}
static void put_name(sqlite3_context *c, u64 address) {
    char name[128] = "";
    struct text t = { name, sizeof name, 0 };
    nucleus_name(nucleus, address, &t);
    put_text(c, *name ? name : 0);
}

/* ---- processors ---- */
static u64 count_processors(struct place *p) {
    return nucleus->boot->processor_count;
}
static void processor_column(struct place *p, sqlite3_context *c, int column) {
    struct standing s = nucleus_standing(nucleus, (u32)p->n);
    if (column == 0)
        sqlite3_result_int64(c, nucleus->boot->processors[p->n]);
    else if (column == 1)
        put_text(c, s.state);
    else if (!s.at)
        sqlite3_result_null(c);
    else if (column == 2)
        sqlite3_result_int64(c, (i64)s.at);
    else
        put_name(c, s.at);
}

/* ---- frames ---- */
static u64 count_frames(struct place *p) {
    u64 at = symbol_address(&nucleus->image, "the_frames");
    p->copied = 0;
    p->same_until = 0;
    return at && look(nucleus->boot->tables, at, &p->frames,
                      sizeof p->frames) == sizeof p->frames
               ? p->frames.count
               : 0;
}

/* 1 or 0, or -1: the list cannot be read */
static int is_taken(struct place *p) {
    u64 word = p->n / 64, first = word / COUNT(p->words) * COUNT(p->words);
    if (!p->copied || first != p->first_word) {
        memset(p->words, 0, sizeof p->words);
        u64 bytes = MIN(sizeof p->words,
                        ROUND_UP(p->rows, 64) / 8 - first * 8);
        p->copied = look(nucleus->boot->tables,
                         (u64)p->frames.taken + first * 8, p->words,
                         bytes) == bytes;
        p->first_word = first;
    }
    return p->copied ? p->words[word - first] >> p->n % 64 & 1 : -1;
}

/* What the boot record says about this frame, or 0: it was free then. */
static const char *known_use(struct place *p) {
    static const char *const uses[] = {
        [USE_IMAGE] = "image",         [USE_STACK] = "stack",
        [USE_TABLES] = "page tables",  [USE_RECORD] = "boot record",
        [USE_BUNDLE] = "bundle",       [USE_START_CODE] = "start code",
        [USE_KEPT_BACK] = "kept back",
    };
    const struct boot_info *b = nucleus->boot;
    const void *map = (const void *)(DIRECT + b->map);
    u64 address = p->n * PAGE;
    if (p->n < p->same_until) return p->use;
    p->use = "no memory";
    p->same_until = ~0ull;
    for (u64 i = 0; i < b->map_bytes / b->map_stride; i++) {
        const struct firmware_range *f = range_at(map, b->map_stride, i);
        u64 end = f->start + f->pages * PAGE;
        if (f->start > address)
            p->same_until = MIN(p->same_until, f->start / PAGE);
        if (address < f->start || address >= end) continue;
        p->use = is_free_after_boot(f->type) ? 0 : "firmware";
        p->same_until = MIN(p->same_until, end / PAGE);
    }
    for (u32 i = 0; i < b->used_count; i++) {
        const struct used_range *u = &b->used[i];
        u64 end = u->start + u->pages * PAGE;
        if (u->start > address)
            p->same_until = MIN(p->same_until, u->start / PAGE);
        if (address < u->start || address >= end) continue;
        p->use = u->use < COUNT(uses) ? uses[u->use] : 0;
        p->same_until = MIN(p->same_until, end / PAGE);
    }
    return p->use;
}

/* What the nucleus has taken for itself before it gave out the first frame */
static const char *own_use(const struct place *p) {
    u64 list = ((u64)p->frames.taken - DIRECT) / PAGE,
        pages = ROUND_UP(ROUND_UP(p->rows, 64) / 8, PAGE) / PAGE;
    return !p->n                    ? "never given out"
           : p->n - list < pages    ? "list of frames"
                                    : 0;
}

static void frame_column(struct place *p, sqlite3_context *c, int column) {
    int taken = is_taken(p);
    const char *use = known_use(p);
    if (!use && taken) use = own_use(p);
    if (column == 0)
        sqlite3_result_int64(c, (i64)(p->n * PAGE));
    else if (taken < 0)
        sqlite3_result_null(c);
    else if (column == 1)
        sqlite3_result_int(c, taken);
    else
        put_text(c, use ? use : taken ? "given out" : "free");
}

/* ---- processes and requests ----
 *
 * Both are arrays in the nucleus. A place that is not in use gives a row of
 * nulls, so ask with "where number is not null". */
static u64 count_processes(struct place *p) { return PROCESSES; }
static u64 count_requests(struct place *p) { return REQUESTS; }

static int read_row(const char *array, u64 n, void *to, u64 bytes) {
    u64 at = symbol_address(&nucleus->image, array);
    return at && look(nucleus->boot->tables, at + n * bytes, to, bytes) ==
                     bytes;
}
/* the number of the process at this address in the nucleus */
static void put_process(sqlite3_context *c, const struct process *at) {
    u32 number;
    if (at && look(nucleus->boot->tables,
                   (u64)at + offsetof(struct process, number), &number,
                   sizeof number) == sizeof number)
        sqlite3_result_int64(c, number);
    else
        sqlite3_result_null(c);
}

static void process_column(struct place *p, sqlite3_context *c, int column) {
    static const char *const states[] = { "new", "ready", "waits", "ended" };
    static struct process r;
    if (!read_row("the_processes", p->n, &r, sizeof r) || !r.in_use) {
        sqlite3_result_null(c);
        return;
    }
    r.name[sizeof r.name - 1] = 0;
    switch (column) {
    case 0: sqlite3_result_int64(c, r.number); return;
    case 1: put_text(c, r.name); return;
    case 2: put_text(c, r.thread <= THREAD_ENDED ? states[r.thread] : 0); return;
    case 3: sqlite3_result_int64(c, r.space.pages); return;
    case 4: sqlite3_result_int64(c, r.space.most); return;
    case 5:
        sqlite3_result_int64(
            c, (i64)(r.used / (nucleus->boot->ticks_per_ms / 1000)));
        return;
    case 6: put_process(c, r.creator); return;
    case 7: sqlite3_result_int64(c, (i64)trap_at(&r.registers)); return;
    }
}

static void request_column(struct place *p, sqlite3_context *c, int column) {
    static const char *const states[] = { "queued", "taken", "answered",
                                          "expired", "unknown" };
    static struct request r;
    if (!read_row("the_requests", p->n, &r, sizeof r) || !r.number) {
        sqlite3_result_null(c);
        return;
    }
    switch (column) {
    case 0: sqlite3_result_int64(c, (i64)r.number); return;
    case 1: put_text(c, r.state <= GONE_UNKNOWN ? states[r.state] : 0); return;
    case 2: put_process(c, r.client); return;
    case 3: put_process(c, r.taker); return;
    case 4: sqlite3_result_int64(c, r.bytes); return;
    }
}

static const struct table {
    const char *name, *columns;
    u64 (*count)(struct place *p); /* and prepares the reading */
    void (*column)(struct place *p, sqlite3_context *c, int column);
} tables[] = {
    { "processors", "create table t(number int, state text, address int,"
                    " name text)", count_processors, processor_column },
    { "frames", "create table t(address int, taken int, use text)",
      count_frames, frame_column },
    { "processes", "create table t(number int, name text, state text,"
                   " pages int, most int, us int, creator int, at int)",
      count_processes, process_column },
    { "requests", "create table t(number int, state text, client int,"
                  " taker int, bytes int)", count_requests, request_column },
};

/* ---- what SQLite wants from every such table ---- */
struct live {
    sqlite3_vtab base;
    const struct table *table;
};

static int connect(sqlite3 *db, void *table, int n, const char *const *words,
                   sqlite3_vtab **made, char **why) {
    struct live *l = sqlite3_malloc(sizeof *l);
    if (!l) return SQLITE_NOMEM;
    *l = (struct live){ .table = table };
    *made = &l->base;
    return sqlite3_declare_vtab(db, l->table->columns);
}
static int disconnect(sqlite3_vtab *v) {
    sqlite3_free(v);
    return SQLITE_OK;
}
/* There is only one way to read it: all rows, in order. */
static int plan(sqlite3_vtab *v, sqlite3_index_info *i) {
    i->estimatedCost = 1000000;
    return SQLITE_OK;
}
static int open_place(sqlite3_vtab *v, sqlite3_vtab_cursor **made) {
    struct place *p = sqlite3_malloc(sizeof *p);
    if (!p) return SQLITE_NOMEM;
    memset(p, 0, sizeof *p);
    *made = &p->base;
    return SQLITE_OK;
}
static int close_place(sqlite3_vtab_cursor *c) {
    sqlite3_free(c);
    return SQLITE_OK;
}
static const struct table *table_of(sqlite3_vtab_cursor *c) {
    return ((struct live *)c->pVtab)->table;
}
static int first_row(sqlite3_vtab_cursor *c, int plan, const char *name, int n,
                     sqlite3_value **values) {
    struct place *p = (struct place *)c;
    p->n = 0;
    p->rows = nucleus->boot ? table_of(c)->count(p) : 0;
    return SQLITE_OK;
}
static int next_row(sqlite3_vtab_cursor *c) {
    ((struct place *)c)->n++;
    return SQLITE_OK;
}
static int is_behind(sqlite3_vtab_cursor *c) {
    const struct place *p = (struct place *)c;
    return p->n >= p->rows;
}
static int column(sqlite3_vtab_cursor *c, sqlite3_context *to, int i) {
    table_of(c)->column((struct place *)c, to, i);
    return SQLITE_OK;
}
static int row_number(sqlite3_vtab_cursor *c, sqlite3_int64 *n) {
    *n = (i64)((struct place *)c)->n;
    return SQLITE_OK;
}

/* Without xCreate, the table is there from the beginning under this name. */
static const sqlite3_module module = {
    .xConnect = connect, .xBestIndex = plan, .xDisconnect = disconnect,
    .xOpen = open_place, .xClose = close_place, .xFilter = first_row,
    .xNext = next_row,   .xEof = is_behind,     .xColumn = column,
    .xRowid = row_number,
};

/* ---- functions ---- */
/* symbol(address): the name in the nucleus that runs now */
static void symbol(sqlite3_context *c, int n, sqlite3_value **v) {
    if (nucleus->boot) put_name(c, (u64)sqlite3_value_int64(v[0]));
}
/* fail(): what happens to the monitor if SQLite has a bug? */
static void fail(sqlite3_context *c, int n, sqlite3_value **v) {
    volatile u64 *nowhere = 0;
    __asm__("" : "+r"(nowhere)); /* the compiler must not know it is 0 */
    *nowhere = 1;
}

int live_start(sqlite3 *db, struct nucleus *n) {
    int bad = 0;
    nucleus = n;
    for (u32 i = 0; i < COUNT(tables); i++)
        bad |= sqlite3_create_module(db, tables[i].name, &module,
                                     (void *)&tables[i]);
    return bad | sqlite3_create_function(db, "symbol", 1, SQLITE_UTF8, 0,
                                         symbol, 0, 0) |
           sqlite3_create_function(db, "fail", 0, SQLITE_UTF8, 0, fail, 0, 0);
}
