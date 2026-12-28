/* history.c — see history.h.
 *
 * Every call into SQLite goes through history_with(). So there is one place
 * that knows what to do if SQLite fails. */
#include "history.h"
#include "../../arch/x86_64/cpu.h"
#include "../../arch/x86_64/processor.h"
#include "../../lib/kernel/faults.h"
#include "../../lib/kernel/log.h"
#include "../../out/sqlite/sqlite3.h"
#include "guard.h"
#include "save.h"

/* %s is the name of the database: main, or kept for the one on the card. */
static const char tables[] =
    "create table if not exists %s.runs(run integer primary key,"
    " boot int, start int, build text, settings text, began text, started int,"
    " ended int, why text, report text, lost int);"
    "create table if not exists %s.events(run int, seq int, ns int,"
    " cpu int, process int, event text, a int, b int, primary key(run, seq))"
    " without rowid;"
    "create table if not exists %s.places(run int, ns int,"
    " processor int, depth int, address int, name text,"
    " primary key(run, ns, processor, depth)) without rowid;"
    "pragma %s.user_version=%d";
/* What the last run did differently from the one before it. Time and processor
 * are left out, because they always differ. For four kinds of events, a is an
 * address, and people read those in hexadecimal digits.
 *
 * Two left joins and not one full join, because SQLite uses no index for that
 * one: with 7,000 events in each run it took 1.8 s, and this takes 5 ms. */
#define SHOW_A(t) \
    " case when " t ".event in ('take', 'give', 'trap', 'trial')" \
    " then printf('%%x', " t ".a) else " t ".a end"
static const char differences[] =
    "create view %s.differences as with"
    " last(run) as (select max(run) from runs),"
    " before(run) as (select max(run) from runs"
    "  where run < (select run from last)),"
    " x as (select seq, event, a, b from events"
    "  where run = (select run from last)"
    "  and (select run from before) is not null),"
    " y as (select seq, event, a, b from events"
    "  where run = (select run from before))"
    " select x.seq as seq, x.event as event," SHOW_A("x") " as a, x.b as b,"
    " y.event as event_before," SHOW_A("y") " as a_before, y.b as b_before"
    " from x left join y on y.seq = x.seq"
    " where x.event is not y.event or x.a is not y.a or x.b is not y.b"
    " union all"
    " select y.seq, null, null, null, y.event," SHOW_A("y") ", y.b"
    " from y left join x on x.seq = y.seq where x.seq is null"
    " order by 1;";

static const struct boot_info *boot;
static struct nucleus *nucleus;
static void *heap;
static struct file_in_memory file; /* bytes: see history_file() */
static sqlite3 *db;
static sqlite3_stmt *insert;
static const char *off = "it has not begun"; /* why there is no history */

static u64 first_run = 1; /* since the machine was started */
/* the present run, as it is written into the table runs */
static struct {
    u64 number, started;
    char build[17], settings[500];
    u64 missed; /* events for which the database had no room */
    const char *why; /* it has ended, or 0 */
    char report[1200];
} run;

u64 history_ns(u64 ticks) {
    u64 t = ticks - boot->loader_started, each = boot->ticks_per_ms;
    return t / each * 1000000 + t % each * 1000000 / each;
}

/* ---- statements of our own ---- */
int history_do(const char *sql) {
    char *why = 0;
    int bad = sqlite3_exec(db, sql, 0, 0, &why);
    if (bad) log("monitor: history: %s\n", why ? why : sqlite3_errstr(bad));
    sqlite3_free(why);
    return !bad;
}

/* One statement. kinds has a letter for each value: i for a number of 64 bits,
 * t for a text, which can be 0. */
static int do_one(const char *sql, const char *kinds, ...) {
    sqlite3_stmt *s = 0;
    va_list values;
    va_start(values, kinds);
    sqlite3_prepare_v2(db, sql, -1, &s, 0);
    for (int i = 0; s && kinds[i]; i++)
        if (kinds[i] == 'i')
            sqlite3_bind_int64(s, i + 1, (i64)va_arg(values, u64));
        else
            sqlite3_bind_text(s, i + 1, va_arg(values, const char *), -1,
                              SQLITE_STATIC);
    va_end(values);
    if (s) sqlite3_step(s);
    int bad = !s || sqlite3_reset(s);
    if (bad) log("monitor: history: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(s);
    return !bad;
}

int history_says(const char *sql, const char *text) {
    sqlite3_stmt *s = 0;
    int same = !sqlite3_prepare_v2(db, sql, -1, &s, 0) &&
               sqlite3_step(s) == SQLITE_ROW &&
               same_text((const char *)sqlite3_column_text(s, 0), text);
    sqlite3_finalize(s);
    return same;
}

i64 history_number(const char *sql) {
    sqlite3_stmt *s = 0;
    i64 n = -1;
    if (!sqlite3_prepare_v2(db, sql, -1, &s, 0) &&
        sqlite3_step(s) == SQLITE_ROW)
        n = sqlite3_column_int64(s, 0);
    sqlite3_finalize(s);
    return n;
}

/* The same, but with values in the text, as sqlite3_mprintf() knows them */
static int do_with(const char *format, ...) {
    va_list values;
    va_start(values, format);
    char *sql = sqlite3_vmprintf(format, values);
    va_end(values);
    int good = sql && history_do(sql);
    sqlite3_free(sql);
    return good;
}

int history_make_tables(const char *database) {
    return do_with(tables, database, database, database, database,
                   HISTORY_FORM);
}
int history_make_differences(const char *database) {
    return do_with(differences, database);
}

/* ---- the database, and what to do if SQLite fails ---- */
static void open_database(void) {
    enum { SMALLEST = 64 };
    sqlite3 *new = 0;
    db = 0;
    /* After a failure, this forgets the old memory without reading it. */
    sqlite3_shutdown();
    sqlite3_config(SQLITE_CONFIG_HEAP, heap, (int)file.room, SMALLEST);
    if (sqlite3_initialize() || sqlite3_open(":memory:", &new) ||
        /* It is not in many pieces from now on, but in this one, like a file.
         * It has no bytes yet, and must not get larger than its room. */
        sqlite3_deserialize(new, "main", file.file, 0, (i64)file.room, 0))
        return;
    db = new;
    if (!do_with("pragma max_page_count=%llu", file.room / PAGE) ||
        !history_make_tables("main") || !history_make_differences("main") ||
        sqlite3_prepare_v3(db, "insert into main.events values(?,?,?,?,?,?,?,?)",
                           -1, SQLITE_PREPARE_PERSISTENT, &insert, 0) ||
        live_start(db, nucleus) || sql_start(db, boot->ticks_per_ms))
        db = 0;
}

static void write_run(void) {
    do_one("insert into main.runs(run, boot, start, build, settings, began,"
           " started, lost) values(?, ?, ?, ?, ?, datetime('now'), ?, 0)",
           "iiitti", run.number, boot->boot_number, (u64)nucleus->starts,
           run.build, run.settings, run.started);
}

static void end_run(sqlite3 *d) {
    do_one("update main.runs set lost = ?2, ended = coalesce(ended, ?3),"
           " why = coalesce(why, ?4), report = coalesce(report, ?5)"
           " where run = ?1",
           "iiitt", run.number, nucleus->events.lost + run.missed,
           history_ns(ticks()), run.why, *run.report ? run.report : 0);
}

static void write_run_again(void) {
    write_run();
    if (run.why) end_run(db);
}

static void begin_afresh(void) {
    if (!guarded(open_database) || !db) {
        off = "the database does not start";
    } else if (run.number) {
        /* The events that are still in the ring go into the new one. */
        nucleus->events.next = nucleus->events.lost = 0;
        first_run = run.number;
        save_forget();
        if (!guarded(write_run_again)) off = "the database fails again";
        else return;
    } else
        return;
    db = 0;
    log("monitor: there is no history: %s\n", off);
}

static void (*wanted)(sqlite3 *);
static void do_wanted(void) { wanted(db); }

int history_with(void (*work)(sqlite3 *)) {
    wanted = work;
    if (!db) return 0;
    if (guarded(do_wanted)) return 1;
    log("monitor: the database has failed. The history begins again.\n");
    begin_afresh();
    return 0;
}

void history_start(const struct boot_info *b, struct nucleus *n,
                   struct region *r) {
    enum { FOR_OTHERS = 8 << 20, LEAST = 4 << 20 };
    boot = b;
    nucleus = n;
    system_start(b);
    fault_catcher = guard_catches;
    processor_with_fractions();
    /* Three equal parts: SQLite's working memory, the database, and room for a
     * copy. To sort all rows once, SQLite needs about as much memory as they
     * have. We do not use take_pages(), which would fill all of it with 0. */
    u64 left = r->end - r->next;
    file.room = left > FOR_OTHERS ? (left - FOR_OTHERS) / 3 / PAGE * PAGE : 0;
    if (file.room < LEAST) {
        off = "the monitor has too little memory";
        log("monitor: there is no history: %s\n", off);
        return;
    }
    heap = at(r, r->next);
    file.file = (u8 *)heap + file.room;
    file.copy = file.file + file.room;
    r->next += 3 * file.room;
    begin_afresh();
    if (db)
        log("monitor: the history has room for %llu MiB\n", file.room >> 20);
}

static void find_bytes(sqlite3 *d) {
    sqlite3_int64 bytes = 0;
    sqlite3_serialize(d, "main", &bytes, SQLITE_SERIALIZE_NOCOPY);
    file.bytes = (u64)bytes;
}
struct file_in_memory history_file(void) {
    if (!history_with(find_bytes)) file.bytes = 0;
    return file;
}

/* ---- events ---- */
static struct event news[1024];
static u64 news_count;

static void write_events(sqlite3 *d) {
    sqlite3_exec(d, "begin", 0, 0, 0);
    for (u64 i = 0; i < news_count; i++) {
        const struct event *e = &news[i];
        const i64 values[] = { (i64)run.number, (i64)event_number(e),
                               (i64)history_ns(e->ticks), e->processor,
                               e->process };
        for (int k = 0; k < 5; k++)
            sqlite3_bind_int64(insert, k + 1, values[k]);
        sqlite3_bind_text(insert, 6,
                          event_names[e->kind < EVENT_KINDS ? e->kind : 0], -1,
                          SQLITE_STATIC);
        sqlite3_bind_int64(insert, 7, (i64)e->a);
        sqlite3_bind_int64(insert, 8, (i64)e->b);
        sqlite3_step(insert);
        if (sqlite3_reset(insert)) run.missed++;
    }
    if (sqlite3_exec(d, "commit", 0, 0, 0)) {
        run.missed += news_count;
        sqlite3_exec(d, "rollback", 0, 0, 0);
    }
}

/* Takes what is in the ring. last: nobody writes there any more. */
static void take_events(int last) {
    if (!nucleus->boot || !db) return;
    do {
        news_count = ring_take(&nucleus->events, news, COUNT(news), last);
        if (news_count) history_with(write_events);
    } while (news_count && last);
}

/* The end of a run is the part that people ask about. So the oldest runs lose
 * their first events. If no run has more than its end, the oldest one loses that
 * as well. Never many rows at once, because SQLite keeps what it deletes in
 * memory until it has finished. */
int history_thin(const char *in, u64 pages, u32 end) {
    enum { FULL = 90, AT_ONCE = 5000 };
    char sql[300];
    sqlite3_snprintf(sizeof sql, sql, "pragma %s.page_count", in);
    i64 used = history_number(sql);
    sqlite3_snprintf(sizeof sql, sql, "pragma %s.freelist_count", in);
    used -= history_number(sql);
    if (used < (i64)(pages * FULL / 100)) return 0;
    sqlite3_snprintf(sizeof sql, sql,
                     "select run from %s.runs r where"
                     " (select max(seq) from %s.events e where e.run = r.run) -"
                     " (select min(seq) from %s.events e where e.run = r.run)"
                     " > %u order by run limit 1", in, in, in, end);
    i64 oldest = history_number(sql);
    if (oldest < 0) {
        sqlite3_snprintf(sizeof sql, sql, "select min(run) from %s.events", in);
        oldest = history_number(sql);
    }
    return do_with("delete from %s.events where run = %lld and seq <"
                   " (select min(seq) from %s.events where run = %lld) + %d",
                   in, oldest, in, oldest, AT_ONCE);
}
static void make_room(sqlite3 *d) {
    enum { END = 10000 };
    history_thin("main", file.room / PAGE, END);
}

u64 history_first_run(void) { return first_run; }
u64 history_millisecond(void) { return boot->ticks_per_ms; }

/* more is at least as large as the number of runs that we have, so no run gets
 * the number of another one. Again only some rows at once. */
int history_renumber(u64 more) {
    u64 first = first_run + more;
    int good = do_with("update main.runs set run = run + %llu;"
                       "update main.places set run = run + %llu", more, more);
    do
        good = good &&
               do_with("update main.events set run = run + %llu where (run, seq)"
                       " in (select run, seq from main.events where run < %llu"
                       "  order by run, seq limit 20000)", more, first);
    while (good && sqlite3_changes(db));
    run.number += more;
    first_run = first;
    return good;
}

static u64 written_lost;
static void write_lost(sqlite3 *d) {
    written_lost = nucleus->events.lost + run.missed;
    do_one("update main.runs set lost = ?2 where run = ?1", "ii", run.number,
           written_lost);
}

void history_look(void) {
    take_events(0);
    if (!news_count) return;
    save_news(0);
    history_with(make_room);
    if (nucleus->events.lost + run.missed != written_lost)
        history_with(write_lost);
}

/* ---- runs ---- */
static void begin_run(sqlite3 *d) { write_run(); }

/* The first line with a name counts, so what follows with the same name has not
 * been in force. */
static int is_first(const char *all, const char *line) {
    size_t name = 0;
    while (line[name] > ' ' && line[name] != '=') name++;
    for (const char *l = all; l < line; l++)
        if ((l == all || l[-1] == '\n') && !memcmp(l, line, name + 1)) return 0;
    return 1;
}

void history_run_begins(const char *settings) {
    struct text t = { run.settings, sizeof run.settings, 0 };
    run.number++;
    run.missed = written_lost = 0;
    run.started = history_ns(ticks());
    nucleus_build(nucleus, run.build);
    run.why = 0;
    run.report[0] = run.settings[0] = 0;
    /* the lines, with a space between two of them */
    for (const char *line = settings; *line;) {
        /* The history is a file that people pass on. No key belongs into it. */
        int wanted = *line > ' ' && is_first(settings, line) &&
                     memcmp(line, "web_key=", 8);
        if (wanted && t.length) put(&t, " ");
        for (; *line && *line != '\n'; line++)
            if (wanted && *line >= ' ') put(&t, "%c", *line);
        if (*line) line++;
    }
    history_with(begin_run);
    save_news(1);
}

static void ends(const char *because) {
    if (!run.number || !nucleus->boot) return;
    if (!run.why) run.why = because;
    take_events(1);
    history_with(end_run);
    save_news(1);
}
void history_run_ends(void) {
    ends("replaced");
}
void history_run_crashed(void) {
    struct text t = { run.report, sizeof run.report, 0 };
    crash_text(&t, &nucleus->record, "nucleus");
    ends("crashed");
    history_places();
}

static void write_places(sqlite3 *d) {
    u64 now = history_ns(ticks());
    history_do("begin");
    for (u32 i = 0; i < nucleus->boot->processor_count; i++) {
        struct standing s = nucleus_standing(nucleus, i);
        for (u32 depth = 0; depth <= CRASH_CALLERS; depth++) {
            u64 address = depth ? s.callers[depth - 1] : s.at;
            char name[128] = "";
            struct text t = { name, sizeof name, 0 };
            if (!address) break;
            nucleus_name(nucleus, address, &t);
            do_one("insert into main.places values(?, ?, ?, ?, ?, ?)", "iiiiit",
                   run.number, now, (u64)nucleus->boot->processors[i],
                   (u64)depth, address, name);
        }
    }
    history_do("commit");
}
void history_places(void) {
    if (!nucleus->boot || !run.number) return;
    history_with(write_places);
    save_news(1);
}

void history_describe(struct text *t) {
    if (!db) {
        put(t, "{\"off\": \"%s\"}", off);
        return;
    }
    put(t, "{\"run\": %llu, \"lost\": %llu, \"bytes\": %llu, \"room\": %llu, "
           "\"card\": ",
        run.number, nucleus->events.lost + run.missed, history_file().bytes,
        file.room);
    save_describe(t);
    put(t, "}");
}
