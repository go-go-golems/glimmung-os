/* sql.c — see sql.h. A statement that comes over the network may only ask, and
 * only for a short time. */
#include "sql.h"
#include "../../arch/x86_64/cpu.h"
#include "../../out/sqlite/sqlite3.h"
#include "../json.h"
#include "../../lib/net/tcp.h"
#include "history.h"

enum { MOST_MS = 2000 };
static u64 millisecond, deadline;
static int foreign; /* the statement that runs is not one of ours */

/* SQLite asks this for each thing that a statement is going to do. */
static int may_do(void *unused, int what, const char *a, const char *b,
                  const char *database, const char *view) {
    static const char *const pragmas[] = { "table_list", "table_info",
                                           "integrity_check" };
    if (!foreign) return SQLITE_OK;
    switch (what) {
    case SQLITE_SELECT:
    case SQLITE_READ:
    case SQLITE_FUNCTION:
    case SQLITE_RECURSIVE: return SQLITE_OK;
    case SQLITE_PRAGMA:
        for (u32 i = 0; i < COUNT(pragmas); i++)
            if (same_text(a, pragmas[i])) return SQLITE_OK;
    }
    return SQLITE_DENY;
}

/* and this one after every few thousand steps. 1 ends the statement. */
static int too_long(void *unused) { return foreign && ticks() > deadline; }

int sql_start(sqlite3 *db, u64 ticks_per_ms) {
    millisecond = ticks_per_ms;
    foreign = 0;
    sqlite3_progress_handler(db, 2000, too_long, 0);
    /* A deep expression would need more stack than we have. */
    sqlite3_limit(db, SQLITE_LIMIT_EXPR_DEPTH, 60);
    sqlite3_limit(db, SQLITE_LIMIT_COMPOUND_SELECT, 20);
    return sqlite3_set_authorizer(db, may_do, 0);
}

/* ---- the answer ---- */
static void put_value(struct text *t, sqlite3_stmt *s, int i) {
    const i64 exact = 1ll << 53; /* JavaScript has no whole numbers above it */
    const char *text;
    switch (sqlite3_column_type(s, i)) {
    case SQLITE_NULL: put(t, "null"); return;
    case SQLITE_INTEGER: {
        i64 n = sqlite3_column_int64(s, i);
        put(t, n > exact || n < -exact ? "\"%lld\"" : "%lld", n);
        return;
    }
    case SQLITE_FLOAT:
        text = (const char *)sqlite3_column_text(s, i);
        /* "Inf" is not JSON */
        if (text && (*text == '-' ? text[1] : *text) <= '9') {
            put(t, "%s", text);
            return;
        }
        put_quoted(t, text ? text : "");
        return;
    case SQLITE_BLOB: {
        const u8 *b = sqlite3_column_blob(s, i);
        put(t, "\"");
        for (int n = sqlite3_column_bytes(s, i); n-- > 0;) put(t, "%02x", *b++);
        put(t, "\"");
        return;
    }
    }
    text = (const char *)sqlite3_column_text(s, i);
    put_quoted(t, text ? text : "");
}

static const struct request *question;
static struct answer *answer;
static int nucleus_held;

static void refuse(const char *why) {
    answer->status = 400;
    answer->kind = "text/plain; charset=utf-8";
    answer->text.length = 0;
    put(&answer->text, "%s\n", why);
}

static void ask(sqlite3 *db) {
    enum { FOR_THE_END = 100 };
    struct text *t = &answer->text;
    sqlite3_stmt *s = 0;
    /* The body has no 0 at its end. What follows is from an older one. */
    const char *text = (const char *)question->body,
               *end = text + question->bytes, *rest = end;
    u64 begin = ticks();
    int more = 0, first = 1, step = SQLITE_DONE;
    deadline = begin + MOST_MS * millisecond;
    foreign = 1;
    int bad = sqlite3_prepare_v2(db, text, (int)question->bytes, &s, &rest);
    while (!bad && rest < end && (*rest <= ' ' || *rest == ';')) rest++;
    if (bad || !s || rest < end) {
        refuse(bad     ? sqlite3_errmsg(db)
               : !s    ? "there is no statement"
                       : "only one statement at a time");
        sqlite3_finalize(s);
        foreign = 0;
        return;
    }
    put(t, "{\"columns\": [");
    int columns = sqlite3_column_count(s);
    for (int i = 0; i < columns; i++) {
        if (i) put(t, ", ");
        put_quoted(t, sqlite3_column_name(s, i));
    }
    put(t, "],\n \"rows\": [");
    while (!more && (step = sqlite3_step(s)) == SQLITE_ROW) {
        size_t before = t->length;
        put(t, first ? "\n  [" : ",\n  [");
        for (int i = 0; i < columns; i++) {
            if (i) put(t, ", ");
            put_value(t, s, i);
        }
        put(t, "]");
        /* a row that did not fit is left out, and the answer says so */
        if (t->length + FOR_THE_END > t->room) {
            t->length = before;
            more = 1;
        }
        first = 0;
    }
    if (!more && step != SQLITE_DONE)
        refuse(sqlite3_errmsg(db));
    else {
        t->at[t->length] = 0;
        put(t, "],\n \"more\": %s, \"held\": %s, \"milliseconds\": %llu}\n",
            more ? "true" : "false", nucleus_held ? "true" : "false",
            (ticks() - begin) / millisecond);
    }
    sqlite3_finalize(s);
    foreign = 0;
}

void sql_ask(const struct request *q, struct answer *a, int held) {
    question = q;
    answer = a;
    nucleus_held = held;
    a->kind = "application/json";
    if (history_with(ask)) return;
    refuse("there is no history, or this question has destroyed it");
    a->status = 409;
}

/* The database changes while the answer is under way. So it is a copy. */
void sql_file(const struct request *q, struct answer *a) {
    struct file_in_memory f = history_file();
    if (!f.bytes || tcp_still_sends(f.copy)) {
        refuse(f.bytes ? "somebody else is just fetching it"
                       : "there is no history");
        a->status = 409;
        return;
    }
    memcpy(f.copy, f.file, f.bytes);
    a->kind = "application/vnd.sqlite3";
    a->body = f.copy;
    a->bytes = (u32)f.bytes;
}
