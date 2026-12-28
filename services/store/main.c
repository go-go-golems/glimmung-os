/* main.c — the program store: it keeps settings and installed services on the
 * memory card, in SQLite. It hears only init, in lines of text as supervisor.h
 * describes them, and an answer begins with + or with -:
 *
 *   open                       -> + as soon as there is a card for us
 *   keep NAME, and an object   -> + these settings of the service are safe
 *   kept NAME                  -> + all of them as an object
 *   install NAME, and a source -> + it is safe
 *   installed                  -> + a name in each line
 *   source NAME                -> + the name, and in the next lines its source
 *   forget NAME                -> + it is not installed. Its settings stay
 *
 * After any error it ends, and init begins it again. So there is no state to
 * repair: what is safe is on the card. */
#include "../../lib/store/files.h"
#include "store.h"

enum { HEAP = 8 << 20, FORM = 1 };
static u8 heap[HEAP] __attribute__((aligned(16)));
static char question[MESSAGE + 1], answer[MESSAGE];
static sqlite3 *db;

static _Noreturn void give_up(const char *what) {
    say("%s: %s", what, db ? sqlite3_errmsg(db) : "no database");
    rest(500ull * MS); /* a card that always fails shall not keep init busy */
    end(1);
}
static void must(const char *sql) {
    if (sqlite3_exec(db, sql, 0, 0, 0)) give_up(sql);
}

static const char tables[] =
    "create table if not exists settings(service text, name text, value text,"
    " changed text, primary key(service, name)) without rowid;"
    "create table if not exists installed(service text primary key,"
    " source text, changed text) without rowid;"
    "pragma user_version=1";

static i64 form(void) {
    sqlite3_stmt *s = 0;
    if (sqlite3_prepare_v2(db, "pragma user_version", -1, &s, 0) ||
        sqlite3_step(s) != SQLITE_ROW)
        give_up("the form of the database");
    i64 n = sqlite3_column_int64(s, 0);
    sqlite3_finalize(s);
    return n;
}

static void open_database(u64 blocks) {
    char sql[60];
    if (!files_start(blocks, FILES_LOG)) give_up("the card cannot be read");
    sqlite3_config(SQLITE_CONFIG_HEAP, heap, HEAP, 64);
    if (sqlite3_initialize() || sqlite3_open("card", &db))
        give_up("the database does not open");
    /* more pages than blocks could never leave the log (monitor/history/save.c)
     * */
    sqlite3_snprintf(sizeof sql, sql, "pragma max_page_count=%llu",
                     files_room());
    must("pragma journal_mode=wal");
    must(sql);
    must("pragma wal_checkpoint(truncate); pragma journal_size_limit=0");
    i64 has = form();
    if (has && has != FORM) {
        say("the card has another form of settings than ours. Nothing is kept");
        for (struct happening h;;) wait(FOR_EVER, &h);
    }
    must(tables);
}

/* One statement with up to two texts. The first column of each row goes into
 * the answer, one in a line. */
static u64 ask_database(const char *sql, const char *a, const char *b, u64 n) {
    sqlite3_stmt *s = 0;
    u64 length = 1;
    int step;
    if (sqlite3_prepare_v2(db, sql, -1, &s, 0)) give_up(sql);
    sqlite3_bind_text(s, 1, a, -1, SQLITE_STATIC);
    if (b) sqlite3_bind_text(s, 2, b, (int)n, SQLITE_STATIC);
    answer[0] = '+';
    while ((step = sqlite3_step(s)) == SQLITE_ROW) {
        const void *text = sqlite3_column_text(s, 0);
        u64 bytes = (u64)sqlite3_column_bytes(s, 0);
        if (length + bytes + 1 > sizeof answer) break;
        if (length > 1) answer[length++] = '\n';
        memcpy(answer + length, text, bytes);
        length += bytes;
    }
    if (step != SQLITE_DONE && step != SQLITE_ROW) {
        /* What was asked is wrong, or there is no room. The card is fine. */
        if (step == SQLITE_ERROR || step == SQLITE_FULL) {
            struct text t = { answer, sizeof answer, 0 };
            put(&t, "-%s", sqlite3_errmsg(db));
            length = t.length;
        } else
            give_up(sql);
    }
    sqlite3_finalize(s);
    return length;
}

static const struct {
    const char *word, *sql;
    int has_body;
} orders[] = {
    /* ->  gives the value as JSON, so "1" and 1 stay different. A setting that
     * is the same as before is not written again. */
    { "keep",
      "insert into settings select ?1, key, ?2 -> fullkey, datetime('now')"
      " from json_each(?2) where true on conflict do update set"
      " value = excluded.value, changed = excluded.changed"
      " where value is not excluded.value", 1 },
    { "kept",
      "select json_group_object(name, json(value)) from settings"
      " where service = ?1", 0 },
    { "install",
      "insert into installed values(?1, ?2, datetime('now'))"
      " on conflict do update set source = excluded.source,"
      " changed = excluded.changed", 1 },
    { "installed",
      "select service from installed where ?1 = '' order by service", 0 },
    { "source",
      "select service || char(10) || source from installed"
      " where service = ?1", 0 },
    { "forget",
      "delete from installed where service = ?1", 0 },
};

static void asked(i64 endpoint, u64 *waits) {
    struct taken t;
    i64 n = take(endpoint, question, MESSAGE, &t);
    if (n < 0) return;
    question[n] = 0;
    char *name = question, *body;
    while (*name && *name != ' ' && *name != '\n') name++;
    if (*name == ' ') *name++ = 0;
    for (body = name; *body && *body != '\n'; body++) {}
    if (*body) *body++ = 0;
    if (same_text(question, "open")) {
        *waits = t.request;
        return;
    }
    for (u32 i = 0; db && i < COUNT(orders); i++) {
        if (!same_text(question, orders[i].word)) continue;
        u64 length = ask_database(orders[i].sql, name,
                                  orders[i].has_body ? body : 0,
                                  (u64)(question + n - body));
        reply(t.request, answer, length);
        return;
    }
    reply(t.request, "-there is no card", 17);
}

i64 program(u64 argument) {
    i64 endpoint = (i64)(argument & 0xffffffff);
    int first = 1; /* there may be a card already */
    driver_signal = (i64)(argument >> 32);
    u64 waits = 0; /* the request that wants to know when we have opened */
    for (;;) {
        struct happening h;
        u64 blocks;
        /* The driver sends its signal when a card comes or goes. */
        if (wait(first ? now() : FOR_EVER, &h)) end(3);
        first = 0;
        if (h.kind == ENDPOINT_HAS) asked(endpoint, &waits);
        if (db && !desk_same_card()) {
            say("the card has gone");
            end(2);
        }
        if (!db && (blocks = desk_open())) {
            open_database(blocks);
            say("settings are kept on the card");
        }
        if (db && waits) {
            reply(waits, "+", 1);
            waits = 0;
        }
    }
}
