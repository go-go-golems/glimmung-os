/* save.c — see save.h.
 *
 * What the card has already is not written down anywhere: we ask the card. So
 * the answer is right after every accident. */
#include "save.h"
#include "../../arch/cpu.h"
#include "../../lib/kernel/log.h"
#include "../../lib/store/files.h"
#include "../../out/sqlite/sqlite3.h"
#include "../../lib/usb/storage.h"
#include "card.h"

/* why nothing is saved, or 0 */
static const char *off = "there is no USB controller";
static u64 room; /* blocks for the database */
static u64 next; /* the time at which we do something again */
static int news;

/* ---- open ---- */

/* The tables have the same names in both databases, and people want to ask
 * about all runs at once. SQLite looks for a name first among the temporary
 * views. The runs of this start of the machine are complete in memory, those
 * before it are on the card. */
static int make_views(void) {
    static const char *const names[] = { "runs", "events", "places" };
    char sql[300];
    for (u32 i = 0; i < COUNT(names); i++) {
        sqlite3_snprintf(sizeof sql, sql,
                         "create view temp.%s as select * from kept.%s where"
                         " run < %llu union all select * from main.%s",
                         names[i], names[i], history_first_run(), names[i]);
        if (!history_do(sql)) return 0;
    }
    return history_make_differences("temp");
}

/* The runs in memory have numbers from 1 on, and so have those on the card. Ours
 * continue where the card ends, if they are not on it already. */
static int number_runs(void) {
    if (history_number("select count(*) from kept.runs k join main.runs m"
                       " using (run, boot, start, build, started)") > 0)
        return 1;
    i64 card = history_number("select coalesce(max(run), 0) from kept.runs"),
        ours = history_number("select coalesce(max(run), 0) from main.runs");
    if (card < 0 || ours < 0) return 0;
    if ((u64)card < history_first_run()) return 1;
    return history_renumber((u64)(card > ours ? card : ours) + 1 -
                            history_first_run());
}

static const char *problem; /* what open_kept() has met, or 0 */

static void open_kept(sqlite3 *db) {
    char sql[60];
    problem = "the database on the card does not open";
    if (!files_start(card_blocks(), FILES_LOG)) return;
    room = files_room();
    /* The card may be gone when we close it. Then nothing can be tidied up. */
    sqlite3_db_config(db, SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 1, 0);
    /* A change with more pages than there are blocks would be safe in the log
     * and could never leave it. So SQLite has to refuse it before. */
    sqlite3_snprintf(sizeof sql, sql, "pragma kept.max_page_count=%llu", room);
    if (!history_do("attach 'card' as kept") ||
        !history_says("pragma kept.journal_mode=wal", "wal") ||
        !history_do(sql) ||
        /* Copy what is in the log, and begin it afresh. Otherwise the next
         * change would share a block with the last one, and a loss of power
         * could take both. The limit: the log is cut whenever it begins afresh,
         * so its old rest counts for nothing. */
        !history_do("pragma kept.wal_checkpoint(truncate);"
                    "pragma kept.journal_size_limit=0"))
        return;
    i64 form = history_number("pragma kept.user_version");
    if (form && form != HISTORY_FORM) {
        problem = "the history on the card has another form than ours";
        return;
    }
    if (history_make_tables("kept") && number_runs() && make_views())
        problem = 0;
}

static void close_kept(sqlite3 *db) {
    if (!sqlite3_get_autocommit(db)) sqlite3_exec(db, "rollback", 0, 0, 0);
    sqlite3_exec(db,
                 "drop view if exists temp.differences;"
                 "drop view if exists temp.runs;"
                 "drop view if exists temp.events;"
                 "drop view if exists temp.places",
                 0, 0, 0);
    sqlite3_exec(db, "detach kept", 0, 0, 0);
}

static void stay_off(const char *why) {
    if (off != why)
        log("monitor: the history is only in memory: %s\n", why);
    off = why;
}

/* A card that we have refused is looked at again when it was out. */
static void try_to_open(void) {
    static int refused;
    const char *wrong = storage_card();
    if (wrong) {
        refused = 0;
        stay_off(wrong);
        return;
    }
    if (refused) return;
    wrong = card_find();
    if (!wrong) {
        problem = "the database in memory has failed";
        history_with(open_kept);
        if (problem) history_with(close_kept);
        wrong = problem;
    }
    refused = wrong != 0;
    if (wrong) {
        stay_off(wrong);
        return;
    }
    off = 0;
    news = 1;
    log("monitor: the history is on the card as well\n");
}

/* ---- save ---- */
enum { AT_ONCE = 20000 };
static int saved, more;

static void save(sqlite3 *db) {
    char sql[300];
    i64 run = history_number(
            "select run from kept.events order by run desc, seq desc limit 1"),
        seq = history_number(
            "select seq from kept.events order by run desc, seq desc limit 1");
    sqlite3_snprintf(sizeof sql, sql,
                     "insert into kept.events select * from main.events"
                     " where (run, seq) > (%lld, %lld) order by run, seq"
                     " limit %d", run, seq, AT_ONCE);
    /* The newest run on the card may have changed since. It goes last, because
     * the statement for the places asks for it. */
    saved = history_do("begin") && history_do(sql);
    more = saved && sqlite3_changes(db) == AT_ONCE;
    saved = saved &&
            history_do("insert or ignore into kept.places select * from"
                       " main.places where run >="
                       " (select coalesce(max(run), 0) from kept.runs)") &&
            history_do("insert or replace into kept.runs select * from"
                       " main.runs where run >="
                       " (select coalesce(max(run), 0) from kept.runs)") &&
            history_do("commit");
}

static void make_room(sqlite3 *db) {
    enum { END = 100000 }; /* events of an old run that stay */
    /* One time takes 5000 events away at most, and fewer where some were lost. A
     * fast nucleus brings AT_ONCE new ones for each time that we come here. */
    enum { TIMES = 20 };
    int i = 0;
    while (i < TIMES && history_thin("kept", room, END)) i++;
    more |= i == TIMES;
}

/* ---- the loop ---- */
void save_news(int now) {
    news = 1;
    if (now) next = 0;
}

void save_forget(void) { off = "the database in memory has failed"; }
int save_works(void) { return !off; }

void save_look(u32 starts) {
    enum { PAUSE = 1000 };
    static u32 known;
    static const char *no_reader;
    if (!starts || ticks() < next) return;
    next = ticks() + PAUSE * history_millisecond();
    if (known != starts) {
        if (!off) history_with(close_kept);
        known = starts;
        no_reader = storage_start();
        if (!off) off = "the card reader has begun again";
    }
    if (no_reader)
        stay_off(no_reader);
    else if (off)
        try_to_open();
    if (off || !news) return;
    news = saved = 0;
    history_with(save);
    if (!saved) {
        history_with(close_kept);
        stay_off("the card has not taken it");
        return;
    }
    history_with(make_room);
    if (more) save_news(1); /* go on at once */
}

void save_describe(struct text *t) {
    if (off)
        put(t, "{\"off\": \"%s\"}", off);
    else
        put(t, "{\"blocks\": %llu}", room);
}
