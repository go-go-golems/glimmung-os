/* routes.c — see routes.h. Every answer that is not a text or bytes is JSON, so
 * that a page and a script can read the same one. Addresses in it are texts,
 * because JavaScript's numbers have only 53 bits. */
#include "routes.h"
#include "../arch/x86_64/cpu.h"
#include "../arch/x86_64/processor.h"
#include "../boot/symbols.h"
#include "../lib/kernel/build_id.h"
#include "../lib/kernel/log.h"
#include "history/history.h"
#include "history/sql.h"
#include "json.h"
#include "look.h"
#include "share.h"

enum { UPLOAD = 16 << 20, SETTINGS = PAGE };

static const struct boot_info *boot;
static struct nucleus *nucleus;
static u8 *upload[2]; /* one has the present nucleus, the other the next */
static int in_use;
static u64 upload_news, reset_at;
static char *settings;

int routes_start(const struct boot_info *b, struct nucleus *n,
                 struct region *r) {
    boot = b;
    nucleus = n;
    u64 first = take_pages(r, 2 * UPLOAD / PAGE + SETTINGS / PAGE);
    if (!first) return 0;
    upload[0] = at(r, first);
    upload[1] = upload[0] + UPLOAD;
    settings = (char *)upload[1] + UPLOAD;
    return 1;
}

static u64 milliseconds(void) {
    return (ticks() - boot->loader_started) / boot->ticks_per_ms;
}

/* ---- JSON ---- */
/* the name that belongs to an address: "trial_hang + 16" */
static void put_name(struct text *t, u64 address) {
    char room[128] = "";
    struct text name = { room, sizeof room, 0 };
    nucleus_name(nucleus, address, &name);
    put_quoted(t, room);
}

static void put_place(struct text *t, u64 address) {
    put(t, "{\"address\": \"%llx\", \"name\": ", address);
    put_name(t, address);
    put(t, "}");
}

/* where something stands, and from where that function was called */
static void put_way(struct text *t, u64 at, const u64 *callers) {
    put(t, "\"at\": ");
    put_place(t, at);
    put(t, ", \"called_from\": [");
    for (u32 i = 0; i < CRASH_CALLERS && callers[i]; i++) {
        if (i) put(t, ", ");
        put_place(t, callers[i]);
    }
    put(t, "]");
}

static void put_crash(struct text *t, const struct crash *c) {
    char report[1200];
    struct text r = { report, sizeof report, 0 };
    crash_text(&r, c, "nucleus");
    put(t, "{\"milliseconds\": %llu, \"report\": ", c->milliseconds);
    put_quoted(t, report);
    put(t, ", ");
    put_way(t, c->registers.rip, c->callers);
    put(t, "}");
}

static void put_processor(struct text *t, u32 i) {
    struct standing s = nucleus_standing(nucleus, i);
    put(t, "{\"number\": %u, \"state\": \"%s\"", nucleus->boot->processors[i],
        s.state);
    if (s.at && nucleus->held) { /* if it has crashed, "crash" says it */
        put(t, ", ");
        put_way(t, s.at, s.callers);
    }
    put(t, "}");
}

static void put_nucleus(struct text *t) {
    const struct nucleus *n = nucleus;
    char build[17];
    nucleus_build(n, build);
    put(t, "{\"build\": \"%s\", \"start\": %u, \"state\": \"%s\", \"processors\": [", build,
        n->starts,
        n->crashed ? "crashed"
        : n->held  ? "held"
                   : "running");
    for (u32 i = 0; i < n->boot->processor_count; i++) {
        if (i) put(t, ", ");
        put_processor(t, i);
    }
    put(t, "], \"crash\": ");
    if (n->crashed)
        put_crash(t, &n->record);
    else
        put(t, "null");
    put(t, "}");
}

/* ---- the routes ---- */
static void state(const struct request *q, struct answer *a) {
    a->kind = "application/json";
    struct text *t = &a->text;
    put(t,
        "{\"monitor\": {\"build\": \"%s\", \"processor\": %u}, "
        "\"boot\": %llu, \"milliseconds\": %llu, \"history\": ",
        build_name(), boot->processors[0], boot->boot_number, milliseconds());
    history_describe(t);
    put(t, ", \"nucleus\": ");
    if (nucleus->boot)
        put_nucleus(t);
    else
        put(t, "null");
    put(t, "}\n");
}

/* from=N: only what was written after the first N bytes. The answer says in a
 * header what the next N is. */
static void log_since(const struct request *q, struct answer *a) {
    static char next[40];
    u64 written = the_log.written, from = query_number(q, "from", 10, 0);
    if (from > written) from = 0; /* it is from an earlier start */
    u64 kept = MIN(written, sizeof the_log.text);
    kept = MIN(kept, a->text.room - 1);
    if (written - from > kept) from = written - kept;
    for (; from < written; from++)
        a->text.at[a->text.length++] =
            the_log.text[from % sizeof the_log.text];
    struct text t = { next, sizeof next, 0 };
    put(&t, "Glimmung-Next: %llu", written);
    a->more = next;
}

static void complain(struct answer *a, u32 status, const char *why) {
    a->status = status;
    put(&a->text, "%s\n", why);
}

/* at=ADDRESS&n=BYTES, in the nucleus's virtual memory. Its direct map shows all
 * the rest. */
static void memory(const struct request *q, struct answer *a) {
    u64 from = query_number(q, "at", 16, 0), n = query_number(q, "n", 10, 256);
    n = MIN(n, a->text.room);
    if (nucleus->boot)
        a->text.length = look(nucleus->boot->tables, from, a->text.at, n);
    if (!a->text.length)
        complain(a, 404, "nothing is mapped there");
    else
        a->kind = "application/octet-stream";
}

/* at=ADDRESS gives the name, name=NAME the address */
static void symbols(const struct request *q, struct answer *a) {
    char name[128];
    a->kind = "application/json";
    u64 address = query_number(q, "at", 16, 0);
    if (query_text(q, "name", name, sizeof name))
        address = symbol_address(&nucleus->image, name);
    put_place(&a->text, address);
    put(&a->text, "\n");
}

static void freeze(const struct request *q, struct answer *a) {
    const char *wrong = nucleus->boot ? nucleus_freeze(nucleus) : 0;
    if (wrong) {
        complain(a, 409, wrong);
        return;
    }
    history_places();
    state(q, a);
}
static void go_on(const struct request *q, struct answer *a) {
    if (nucleus->boot) nucleus_continue(nucleus);
    state(q, a);
}

/* What the nucleus is told of glimmung.cfg: first the lines of this request,
 * because the first one with a name counts, then the file. Our key is none of
 * its business. */
static void write_settings(const char *first) {
    struct text t = { settings, SETTINGS, 0 };
    put(&t, "%s\n", first);
    for (const char *line = (const char *)(DIRECT + boot->settings); *line;) {
        size_t n = 0;
        while (line[n] && line[n] != '\n') n++;
        for (size_t i = 0; i < n && memcmp(line, "key=", MIN(n, 4)); i++)
            put(&t, "%c", line[i]);
        put(&t, "\n");
        line += line[n] ? n + 1 : n;
    }
}

/* The order matters: what the old nucleus has written can be read only after it
 * writes no more, and before the new one takes its memory. */
static const u8 *programs;
static u64 programs_bytes;

static const char *start(const void *file, u64 bytes, const char *lines) {
    const char *wrong = nucleus_check(boot, file, bytes);
    if (!wrong) wrong = nucleus_stop(nucleus, boot);
    if (!wrong) {
        routes_watch_nucleus();
        history_run_ends();
        write_settings(lines);
        wrong = nucleus_start(nucleus, boot, file, bytes, settings, programs,
                              programs_bytes);
        history_run_begins(settings);
        share_begin(nucleus);
    }
    if (wrong) log("monitor: the nucleus does not run: %s\n", wrong);
    return wrong;
}

const char *routes_first_nucleus(void) {
    programs = (const u8 *)(DIRECT + boot->bundle);
    programs_bytes = boot->bundle_bytes;
    return start((const void *)(DIRECT + boot->next_kernel),
                 boot->next_kernel_bytes, "");
}

void routes_watch_nucleus(void) {
    if (nucleus_watch(nucleus)) history_run_crashed();
}

/* The body is the file of a nucleus, or empty: the same one again. If programs=N
 * is there, its bytes from N on are the programs. set=LINES are settings. */
static void replace(const struct request *q, struct answer *a) {
    char lines[256] = "";
    query_text(q, "set", lines, sizeof lines);
    const void *file = q->bytes ? q->body : nucleus->image.file;
    u64 bytes = q->bytes ? q->bytes : nucleus->image.bytes;
    upload_news = 0;
    const u8 *old = programs;
    u64 old_bytes = programs_bytes, border = query_number(q, "programs", 10, 0);
    if (q->bytes && border && border < bytes) {
        programs = q->body + border;
        programs_bytes = bytes - border;
        bytes = border;
    }
    const char *wrong = start(file, bytes, lines);
    if (wrong) {
        programs = old;
        programs_bytes = old_bytes;
        complain(a, 409, wrong);
        return;
    }
    if (q->bytes) in_use = !in_use;
    state(q, a);
}

/* the file that this nucleus was made of, byte for byte */
static void file(const struct request *q, struct answer *a) {
    a->kind = "application/octet-stream";
    a->body = nucleus->image.file;
    a->bytes = (u32)nucleus->image.bytes;
}

static void reset(const struct request *q, struct answer *a) {
    put(&a->text, "the machine restarts\n");
    reset_at = milliseconds() + 100;
    log("monitor: somebody asks for a restart of the machine\n");
}

void routes_look(void) {
    if (reset_at && milliseconds() > reset_at) processor_reset();
}

static void sql(const struct request *q, struct answer *a) {
    sql_ask(q, a, nucleus->held || nucleus->crashed);
}

/* ---- the page for a browser (monitor/page/) ---- */
#define PAGE_FILE(name) extern const u8 name[], name##_end[]
PAGE_FILE(page_html);
PAGE_FILE(page_css);
PAGE_FILE(page_js);
PAGE_FILE(page_colors);

static void page_file(struct answer *a, const char *kind, const u8 *from,
                      const u8 *end) {
    a->kind = kind;
    a->body = from;
    a->bytes = (u32)(end - from);
    /* The browser takes nothing from elsewhere, runs nothing that is written
     * into the page, and shows the page in no frame of another one. */
    a->more = "Content-Security-Policy: default-src 'none'; script-src 'self'; "
              "style-src 'self'; connect-src 'self'; img-src data:; "
              "base-uri 'none'; form-action 'none'; frame-ancestors 'none'";
}
static void page(const struct request *q, struct answer *a) {
    page_file(a, "text/html; charset=utf-8", page_html, page_html_end);
}
static void page_looks(const struct request *q, struct answer *a) {
    page_file(a, "text/css; charset=utf-8", page_css, page_css_end);
}
static void page_program(const struct request *q, struct answer *a) {
    page_file(a, "text/javascript; charset=utf-8", page_js, page_js_end);
}
static void colors(const struct request *q, struct answer *a) {
    page_file(a, "text/css; charset=utf-8", page_colors, page_colors_end);
}

static const struct {
    const char *method, *path;
    void (*answer)(const struct request *q, struct answer *a);
    int open; /* it tells nothing, so nobody needs a key */
} routes[] = {
    { "GET", "/", page, 1 },
    { "GET", "/page.css", page_looks, 1 },
    { "GET", "/page.js", page_program, 1 },
    { "GET", "/colors.css", colors, 1 },
    { "GET", "/state", state, 0 },
    { "GET", "/log", log_since, 0 },
    { "GET", "/memory", memory, 0 },
    { "GET", "/symbols", symbols, 0 },
    { "POST", "/freeze", freeze, 0 },
    { "POST", "/continue", go_on, 0 },
    { "GET", "/nucleus", file, 0 },
    { "POST", "/nucleus", replace, 0 },
    { "POST", "/reset", reset, 0 },
    { "POST", "/sql", sql, 0 },
    { "GET", "/history.db", sql_file, 0 },
};

int route_is_open(const struct request *q) {
    for (u32 i = 0; i < COUNT(routes); i++)
        if (routes[i].open && same_text(routes[i].path, q->path)) return 1;
    return 0;
}

u8 *route_room(const struct request *q, u32 bytes, u8 *small) {
    if (same_text(q->path, "/sql")) return bytes <= SMALL_BODY ? small : 0;
    /* One upload at a time. One that has stopped is forgotten when nothing has
     * come for so long that its connection is closed (tcp.c, PATIENCE). */
    enum { SILENCE = 40000 };
    if (!same_text(q->path, "/nucleus") || bytes > UPLOAD ||
        (upload_news && milliseconds() - upload_news < SILENCE))
        return 0;
    route_room_used();
    return upload[!in_use];
}
void route_room_used(void) { upload_news = milliseconds(); }

void route(const struct request *q, struct answer *a) {
    int known = 0;
    for (u32 i = 0; i < COUNT(routes); i++) {
        if (!same_text(routes[i].path, q->path)) continue;
        known = 1;
        if (!same_text(routes[i].method, q->method)) continue;
        routes[i].answer(q, a);
        return;
    }
    if (known)
        complain(a, 405, "this address does not know that method");
    else
        complain(a, 404, "there is nothing at this address");
}
