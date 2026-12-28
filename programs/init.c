/* init.c — the first program. It starts all others from the bundle, and decides
 * what takes the place of what. Until there is a system to run, the settings say
 * what it shows: demo=NAME. */
#include "../lib/program/bundle.h"
#include "init/supervisor.h"
#include "../runtimes/quickjs/js.h"
#include "lib/counter.h"
#include "lib/program.h"

static u64 bundle_bytes;
static int failures;

static void check(int good, const char *what) {
    if (good) return;
    failures++;
    say("FAILED: %s", what);
}

/* ---- starting and ending programs ---- */
i64 prepare_with(const char *name, u64 most, u64 stack, u64 *entry) {
    const u8 *bundle = (const void *)PROGRAM_BUNDLE;
    const struct bundle_entry *e;
    for (u64 i = 0; (e = bundle_at(bundle, bundle_bytes, i)); i++)
        if (same_text(e->name, name))
            return process_load(name, bundle + e->offset, e->bytes, most, stack,
                                entry);
    return NO_SUCH_HANDLE;
}
static i64 prepare(const char *name, u64 *entry) {
    return prepare_with(name, 64, PROGRAM_STACK_PAGES, entry);
}
static i64 begin(const char *name, u64 argument) {
    u64 entry;
    i64 p = prepare(name, &entry);
    check(p > 0, name);
    if (p > 0) process_start(p, entry, PROGRAM_STACK_TOP - 8, argument);
    return p;
}
/* waits until it has ended, reads the report and forgets it */
static struct process_report farewell(i64 process) {
    struct process_report r = { 0 };
    struct happening h;
    while (!process_ask(process, &r) && r.state < PROCESS_ENDED)
        wait(FOR_EVER, &h);
    handle_close(process);
    return r;
}

/* ---- the counter ---- */
static i64 public;                           /* the endpoint for clients */
static struct { i64 process, private; } counter; /* the one that serves now */

static i64 ask_counter(i64 at, u32 what, i64 number, i64 *count) {
    struct counter_question q = { what, 0, number };
    struct counter_answer a = { 0 };
    i64 got = ask(at, &q, sizeof q, &a, sizeof a, now() + 1000ull * MS);
    *count = a.count;
    return got == sizeof a ? 0 : got;
}

static void begin_counter(u64 version, i64 count) {
    u64 entry;
    i64 said;
    counter.process = prepare("counter", &entry);
    counter.private = endpoint_create();
    check(counter.process > 0 && counter.private > 0 &&
              grant(counter.process, counter.private, MAY_TAKE) > 0 &&
              grant(counter.process, public, MAY_TAKE) > 0,
          "a counter could not be prepared");
    endpoint_bind(counter.private, counter.process);
    process_start(counter.process, entry, PROGRAM_STACK_TOP - 8, version);
    check(!ask_counter(counter.private, ADD, count, &said) && said == count,
          "a new counter does not begin where it should");
    endpoint_bind(public, counter.process);
}
/* Nobody notices: what the old one has taken it answers, and the rest waits. */
static void replace_counter(u64 version) {
    i64 count = 0;
    endpoint_bind(public, 0);
    check(!ask_counter(counter.private, HAND_OVER, 0, &count),
          "the old counter does not hand over");
    handle_close(counter.private);
    farewell(counter.process);
    begin_counter(version, count);
}
static i64 begin_client(u32 thousands) {
    u64 entry;
    i64 p = prepare("client", &entry), h = grant(p, public, MAY_SEND);
    check(p > 0 && h > 0, "a client could not be prepared");
    process_start(p, entry, PROGRAM_STACK_TOP - 8, (u64)thousands << 32 | (u64)h);
    return p;
}

/* ---- demonstrations ---- */
static void show_replace(void) {
    enum { TIMES = 100 };
    struct process_report r = { 0 };
    u64 version = 1;
    begin_counter(version, 0);
    i64 client = begin_client(100);
    for (int i = 0; i < TIMES; i++) {
        rest(3 * MS);
        version = 3 - version;
        replace_counter(version);
    }
    process_ask(client, &r);
    check(r.state == PROCESS_RUNS, "the client was done before the last one");
    r = farewell(client);
    check(r.state == PROCESS_ENDED && !r.result, "the client is not content");
    say("the counter was replaced %d times, version %llu serves now", TIMES,
        version);
}

static void show_wrong(void) {
    begin_counter(COUNTER_WRONG, 0);
    struct process_report r = farewell(begin_client(10));
    check(r.state == PROCESS_ENDED && r.result == 2,
          "the client did not notice a wrong answer");
}

static void show_trouble(void) {
    static const struct { char how; u64 trap; } cases[] = {
        { 'n', 14 }, { 'k', 14 }, { 'c', 14 }, { 'i', 13 },
        { 'o', 13 }, { 's', 14 },
    };
    for (u32 i = 0; i < COUNT(cases); i++) {
        struct process_report r = farewell(begin("trouble", (u64)cases[i].how));
        check(r.state == PROCESS_FAILED && r.trap == cases[i].trap,
              "a program that should have failed");
    }
    /* and one that asks for more memory than it may have */
    u64 entry;
    i64 p = prepare("trouble", &entry), got = 0;
    for (u64 at = 0; !got; at += PAGE)
        got = memory_add(&(struct memory_order){ p, 0x10000000 + at, PAGE, 0, 0,
                                                 1, 0 });
    struct process_report r;
    process_ask(p, &r);
    check(got == NO_ROOM && r.pages == 64, "the limit of memory");
    handle_close(p);
    say("everybody who misbehaved has ended, and nobody else");
}

static void show_turns(void) {
    i64 loops[2] = { begin("trouble", 'l'), begin("trouble", 'l') };
    u64 begun = now(), latest = 0;
    struct process_report r[2];
    for (int i = 1; i <= 20; i++) {
        u64 due = begun + (u64)i * 20 * MS;
        struct happening h;
        wait(due, &h);
        u64 late = now() - due;
        if (late > latest) latest = late;
    }
    for (int i = 0; i < 2; i++) process_ask(loops[i], &r[i]);
    u64 a = r[0].nanoseconds / MS, b = r[1].nanoseconds / MS;
    say("two that never rest had %llu and %llu ms, and I was woken %llu us late "
        "at most", a, b, latest / 1000);
    check(a + 12 > b && b + 12 > a && a > 100, "the two had the same");
    check(latest < 12 * MS, "I was woken in time");
}

/* two that never rest and one that waits, for somebody who looks on */
static void show_stay(void) {
    begin("trouble", 'l');
    begin("trouble", 'l');
    rest(3600000ull * MS);
}

static void show_thousand(void) {
    for (int i = 0; i < 1000; i++) {
        i64 p = begin("trouble", i % 2 ? 'l' : ' ');
        if (i % 2) process_stop(p);
        farewell(p);
    }
    say("a thousand programs have come and gone");
}

/* What a client learns when its counter fails. The counts are what the counter
 * had done; the client cannot see them. */
static void show_fates(void) {
    struct happening h;
    struct counter_question q = { ADD, 0, 1 };
    i64 count;
    begin_counter(1, 0);
    for (u32 what = FAIL_BEFORE; what <= FAIL_AFTER; what++) {
        /* the second request is behind the one that kills the counter */
        q.what = what;
        i64 first = send(public, &q, sizeof q, now() + 1000ull * MS,
                         sizeof(struct counter_answer));
        q.what = ADD;
        i64 second = send(public, &q, sizeof q, now() + 1000ull * MS,
                         sizeof(struct counter_answer));
        check(farewell(counter.process).state == PROCESS_FAILED, "it failed");
        check(collect(first, 0, 0) == UNKNOWN, "a taken request: unknown");
        check(collect(second, 0, 0) == NOT_YET, "one that waits goes on");
        handle_close(counter.private);
        begin_counter(2, 10);
        wait(FOR_EVER, &h);
        struct counter_answer a;
        check(h.kind == REQUEST_HAS_ENDED && h.which == second &&
                  collect(second, &a, sizeof a) == sizeof a && a.count == 11,
              "and the next counter answers it");
    }
    /* nobody takes it, and its time ends */
    endpoint_bind(public, 0);
    check(ask_counter(public, ADD, 1, &count) == EXPIRED, "nobody took it");
    /* I take a request, lose the endpoint, and may still answer once */
    i64 mine = endpoint_create();
    endpoint_bind(mine, 0);
    i64 me = send(mine, &q, sizeof q, FOR_EVER, 0);
    struct taken t;
    check(take(mine, &q, sizeof q, &t) == NOT_ALLOWED, "not the receiver");
    check(reply((u64)me, &q, 8) == NO_SUCH_REQUEST, "nobody has taken it");
    check(collect(me, 0, 0) == NOT_YET, "nor answered");
    handle_close(mine);
    check(collect(me, 0, 0) == EXPIRED, "its endpoint is gone");
    check(send(mine, &q, 8, 0, 0) == NO_SUCH_HANDLE, "an old handle");
    i64 other = endpoint_create();
    check(other > 0 && other != mine, "a place has a new number");
    check(call(99, 0, 0, 0, 0) == NO_SUCH_CALL, "no such call");
    check(call(CALL_LOG, 0xffff800000001000, 8, 0, 0) == BAD_ADDRESS,
          "the nucleus reads only my memory for me");
    check(send(other, (void *)0x1000, 8, 0, 0) == BAD_ADDRESS, "nor this");
    for (int i = 0; i < REQUESTS_EACH; i++) send(other, &q, 8, FOR_EVER, 0);
    check(send(other, &q, 8, FOR_EVER, 0) == NO_ROOM, "too many requests");
    say("every request has the end that it should have");
}

/* ---- JavaScript ---- */
enum { JS_PAGES = 4096 };
/* the program that evaluates lines, and where it takes them */
static i64 begin_js(i64 *at) {
    u64 entry;
    i64 p = prepare_with("js", JS_PAGES, JS_STACK_PAGES, &entry);
    *at = endpoint_create();
    check(p > 0 && *at > 0 && grant(p, *at, MAY_TAKE) > 0 &&
              !memory_lend(p, PROGRAM_BUNDLE, (void *)PROGRAM_BUNDLE,
                           ROUND_UP(bundle_bytes, PAGE)),
          "js could not be prepared");
    endpoint_bind(*at, p);
    process_start(p, entry, PROGRAM_STACK_TOP - 8,
                  bundle_bytes | JS_LINES);
    return p;
}
static char answer[MESSAGE + 1];
/* the line must have no " and no \ */
static i64 evaluate(i64 at, const char *line) {
    char question[512];
    struct text t = { question, sizeof question, 0 };
    put(&t, "{\"eval\": \"%s\"}", line);
    i64 got = ask(at, question, t.length, answer, MESSAGE,
                  now() + 5000ull * MS);
    answer[MAX(got, 0)] = 0;
    return got;
}

static void show_js(void) {
    static const struct { const char *line, *answer; } lines[] = {
        { "1 + 1", "{\"value\":2}" },
        { "0.1 + 0.2", "{\"value\":0.30000000000000004}" },
        { "2n ** 100n", "{\"value\":\"1267650600228229401496703205376\"}" },
        { "'aXbX'.replace(/X/g, '-')", "{\"value\":\"a-b-\"}" },
        { "JSON.parse(JSON.stringify({ a: [1, null, 'x'] }))",
          "{\"value\":{\"a\":[1,null,\"x\"]}}" },
        { "Math.sin(1)", "{\"value\":0.8414709848078965}" },
        { "(async () => (await 6) * 7)()", "{\"value\":42}" },
        { "const six = await 6; six * 9", "{\"value\":54}" },
        { "throw new Error('no')", "{\"error\":\"Error: no\"}" },
        { "1 +", "{\"error\":\"SyntaxError: " },
        { "(function f() { f() })()", "{\"error\":\"InternalError: stack " },
        { "for (;;);", "{\"error\":\"InternalError: interrupted\"}" },
        { "(async () => { await 1; for (;;); })()",
          "{\"error\":\"InternalError: interrupted\"}" },
        { "3 * 3", "{\"value\":9}" },
    };
    struct process_report r = { 0 };
    i64 at, begun = (i64)now(), p = begin_js(&at);
    for (u32 i = 0; i < COUNT(lines); i++) {
        i64 before = (i64)now(), got = evaluate(at, lines[i].line);
        u64 us = (u64)((i64)now() - before) / 1000;
        u64 n = strlen(lines[i].answer);
        int good = got >= (i64)n && !memcmp(answer, lines[i].answer, n);
        if (!i) {
            process_ask(p, &r);
            say("js is ready after %llu us and has %llu pages",
                now() / 1000 - (u64)begun / 1000, r.pages);
        }
        say("%s -> %s (%lld, %llu us)", lines[i].line, answer, got, us);
        check(good, lines[i].line);
    }
    /* All the memory that it can get. It may survive that or not; nobody else
     * notices. */
    i64 got = evaluate(at,
                       "(() => { for (const all = [];;) all.push([all]) })()");
    process_ask(p, &r);
    say("all memory -> %s (%lld), and js %s with %llu pages", answer, got,
        r.state == PROCESS_RUNS ? "goes on" : "has ended", r.pages);
    check(got > 0 ? !memcmp(answer, "{\"error\"", 8) : r.state > PROCESS_RUNS,
          "the limit of js's memory");
    check(r.pages + MESSAGE / PAGE < JS_PAGES, "it has room for its messages");
    if (r.state == PROCESS_RUNS)
        check(evaluate(at, "4 * 4") > 0 && same_text(answer, "{\"value\":16}"),
              "js goes on after that");
    process_stop(p);
    farewell(p);
    handle_close(at);
}

static const struct { const char *name; void (*show)(void); } shows[] = {
    { "replace", show_replace }, { "wrong", show_wrong },
    { "trouble", show_trouble }, { "turns", show_turns },
    { "thousand", show_thousand }, { "fates", show_fates },
    { "stay", show_stay }, { "js", show_js },
};

i64 program(u64 argument) {
    char demo[24] = "none";
    bundle_bytes = argument;
    public = endpoint_create();
    setting((const char *)PROGRAM_SETTINGS, "demo", demo, sizeof demo);
    for (u32 i = 0; i < COUNT(shows); i++)
        if (same_text(shows[i].name, demo)) shows[i].show();
    if (same_text(demo, "none")) supervise(bundle_bytes);
    say("%s: %s", demo, failures ? "FAILED" : "good");
    return failures;
}
