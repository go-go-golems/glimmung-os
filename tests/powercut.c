/* powercut.c — a card that loses its power again and again while SQLite writes
 * to it, with the files.c and the sqlite3.o of the monitor. A port of devloop's
 * trial 02-powercut.c (ticket F12-SERVICES).
 *
 *   powercut CARDS [MISTAKE]
 *
 * What is written waits in a list, and a flush makes all of it safe. When the
 * power goes, each waiting block has arrived or not, in any order. Some are torn:
 * a part of their 512-byte sectors is new, the others are old. Some have garbage.
 * Afterwards the database is opened again, and we ask:
 *
 *   1. Does SQLite find it whole?
 *   2. Is every change there whose commit was answered?
 *   3. Is there no half change?
 *
 * MISTAKE plants a mistake in the card, to see whether the questions find it. */
#include "../monitor/history/card.h"
#include "../monitor/history/files.h"
#include "../monitor/history/history.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCKS = 1024, LOG = 200, LIST = 65536 };
static u64 chance;
static u32 any(void) {
    chance ^= chance << 13, chance ^= chance >> 7, chance ^= chance << 17;
    return (u32)(chance >> 16);
}

/* ---- the card ---- */
static u8 medium[BLOCKS][PAGE];
static struct {
    u64 block;
    u8 data[PAGE];
} waiting[LIST];
static u32 waits;
static int newest[BLOCKS]; /* 1 + the last one in the list for this block */
static long steps, cut_at, writes, flushes;
static int off, mistake;
enum { LYING_FLUSH = 1, ONE_SIZE = 2 };

static void power_goes(void) {
    off = 1;
    for (u32 i = 0; i < waits; i++) {
        u8 *at = medium[waiting[i].block];
        u32 how = any() % 8;
        if (how < 4) memcpy(at, waiting[i].data, PAGE);
        for (int s = 0; how == 4 && s < 8; s++)
            if (any() & 1) memcpy(at + s * 512, waiting[i].data + s * 512, 512);
        for (int s = 0; how == 5 && s < PAGE; s++) at[s] = (u8)any();
    }
    waits = 0;
    memset(newest, 0, sizeof newest);
}
static int goes_on(void) {
    if (!off && ++steps == cut_at) power_goes();
    return !off;
}

int card_read(u64 block, u32 n, void *to) {
    if (off || block + n > BLOCKS) return 0;
    for (u32 i = 0; i < n; i++, block++)
        memcpy((u8 *)to + i * PAGE,
               newest[block] ? waiting[newest[block] - 1].data : medium[block],
               PAGE);
    return 1;
}
int card_write(u64 block, u32 n, const void *from) {
    for (u32 i = 0; i < n; i++, block++) {
        if (!block || block >= BLOCKS || waits == LIST) abort();
        if (!goes_on()) return 0;
        if (mistake == ONE_SIZE && block == 2) block = 1;
        writes++;
        waiting[waits].block = block;
        memcpy(waiting[waits].data, (const u8 *)from + i * PAGE, PAGE);
        newest[block] = (int)++waits;
    }
    return 1;
}
int card_flush(void) {
    if (!goes_on()) return 0;
    flushes++;
    if (mistake == LYING_FLUSH && any() % 10 == 0) return 1;
    for (u32 i = 0; i < waits; i++)
        memcpy(medium[waiting[i].block], waiting[i].data, PAGE);
    waits = 0;
    memset(newest, 0, sizeof newest);
    return 1;
}

/* for system.c */
u64 history_ns(u64 ticks) { return ticks; }

/* ---- the work ---- */
static int run(sqlite3 *db, const char *sql) {
    return !sqlite3_exec(db, sql, 0, 0, 0);
}
static i64 number(sqlite3 *db, const char *sql) {
    sqlite3_stmt *s = 0;
    i64 n = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &s, 0)) return -2;
    int step = sqlite3_step(s);
    if (step == SQLITE_ROW) n = sqlite3_column_int64(s, 0);
    else if (step != SQLITE_DONE) n = -3;
    sqlite3_finalize(s);
    return n;
}

/* the same as in save.c */
static sqlite3 *open_card(void) {
    sqlite3 *db = 0;
    if (!files_start(BLOCKS, LOG)) return 0;
    if (sqlite3_open("card", &db)) return sqlite3_close(db), (sqlite3 *)0;
    sqlite3_db_config(db, SQLITE_DBCONFIG_NO_CKPT_ON_CLOSE, 1, 0);
    run(db, "pragma cache_size=20");
    run(db, "pragma journal_mode=wal");
    run(db, "pragma wal_autocheckpoint=60");
    run(db, "pragma wal_checkpoint(truncate)");
    run(db, "pragma journal_size_limit=0");
    return db;
}

/* Change n: 1 to 6 rows, some of them long, old rows go, and a row says how many
 * there should be. */
static int change(sqlite3 *db, i64 n) {
    char sql[600];
    int rows = 1 + (int)(n * 7 % 6), good = run(db, "begin immediate");
    for (int i = 0; good && i < rows; i++) {
        sqlite3_snprintf(sizeof sql, sql,
                         "insert into r values(%lld, %d, hex(randomblob(%d)))",
                         n, i, (int)((n * 37 + i * 911) % 5000));
        good = run(db, sql);
    }
    sqlite3_snprintf(sizeof sql, sql,
                     "insert into done values(%lld, %d);"
                     "delete from r where n < %lld;"
                     "delete from done where n < %lld;"
                     "update total set rows = (select count(*) from r),"
                     " last = %lld", n, rows, n - 60, n - 60, n);
    good = good && run(db, sql) && run(db, "commit");
    if (!good) run(db, "rollback");
    return good;
}

static long broken, lost, half, closed, cuts, changes, checks;
/* The number of the last change, or -1: something is wrong */
static i64 check(sqlite3 *db, i64 answered) {
    sqlite3_stmt *s = 0;
    int whole = 0;
    if (!sqlite3_prepare_v2(db, "pragma integrity_check", -1, &s, 0) &&
        sqlite3_step(s) == SQLITE_ROW)
        whole = !strcmp((const char *)sqlite3_column_text(s, 0), "ok");
    sqlite3_finalize(s);
    i64 last = number(db, "select last from total");
    int torn =
        number(db, "select count(*) from done d where k <>"
                   " (select count(*) from r where n = d.n)") ||
        number(db, "select (select rows from total) -"
                   " (select count(*) from r)") ||
        (last > 0 && number(db, "select max(n) from done") != last) ||
        last > answered + 1;
    if (off) return answered; /* asked while the power went: the next life */
    checks++;
    broken += !whole;
    lost += last < answered;
    half += torn;
    return whole && last >= answered && !torn ? last : -1;
}

int main(int count, char **words) {
    static u8 heap[8 << 20] __attribute__((aligned(16)));
    static const char tables[] =
        "begin; create table r(n int, i int, t text);"
        "create index ri on r(n, i);"
        "create table done(n integer primary key, k int);"
        "create table total(rows int, last int);"
        "insert into total values(0, 0); commit";
    static struct boot_info boot = { .ticks_per_ms = 1000000 };
    int cards = count > 1 ? atoi(words[1]) : 200;
    mistake = count > 2 ? atoi(words[2]) : 0;
    system_start(&boot);
    sqlite3_config(SQLITE_CONFIG_HEAP, heap, (int)sizeof heap, 64);
    if (sqlite3_initialize()) return 2;
    for (int card = 0; card < cards; card++) {
        chance = 1000003 + (u64)card * 7919;
        /* an old card: every block has something in it */
        for (u64 i = 0; i < sizeof medium / 4; i++) ((u32 *)medium)[i] = any();
        off = 0, waits = 0;
        memset(newest, 0, sizeof newest);
        i64 answered = 0;
        int made = 0;
        for (int life = 0; life < 10 && answered >= 0; life++, cuts++) {
            off = 0, steps = 0;
            cut_at = 1 + any() % (life % 3 == 2 ? 12 : 400);
            sqlite3 *db = open_card();
            if (!db) {
                closed += !off;
                continue;
            }
            i64 there = number(db, "select count(*) from sqlite_schema");
            if (!off && made && there != 4) {
                lost++;
                sqlite3_close(db);
                break;
            }
            if (!off && (there > 0 || run(db, tables))) {
                made = 1;
                answered = check(db, answered);
                while (!off && answered >= 0 && change(db, answered + 1))
                    answered++, changes++;
            }
            sqlite3_close(db);
        }
    }
    printf("%ld losses of power, %ld changes, %ld blocks written, %ld flushes, "
           "%ld checks: %ld not whole, %ld lost, %ld half, %ld do not open\n",
           cuts, changes, writes, flushes, checks, broken, lost, half, closed);
    int bad = broken || lost || half || closed;
    puts(bad == (mistake != 0) ? "ok" : "FAILED");
    return bad != (mistake != 0);
}
