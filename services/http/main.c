/* main.c — the HTTP service: the door for a developer, at port 8080. It knows no
 * service. Who is there, and what is installed, it asks init, whose answers it
 * passes on. While one of them is on its way, it serves others. */
#include "../../lib/net/http.h"
#include "../../lib/net/net.h"
#include "../../lib/net/tcp.h"
#include "../../arch/x86_64/cpu.h"
#include "../../programs/lib/program.h"

static i64 system_; /* the endpoint of init */
extern i64 driver_signal; /* card.c */

/* ---- questions to init: a line, and what follows it ---- */
static struct pending {
    i64 request; /* 0: this place is free */
    u32 connection, life;
    const char *kind; /* of the answer */
} pending[REQUESTS_EACH];
static char message[MESSAGE + 1];

static void complain(struct answer *a, u32 status, const char *why) {
    a->status = status;
    a->kind = "text/plain; charset=utf-8";
    a->text.length = 0;
    put(&a->text, "%s\n", why);
}

/* Puts the request off until init has answered. */
static void ask_init(const struct request *q, struct answer *a,
                     const char *kind, const char *verb, const char *name,
                     const void *more, u32 bytes) {
    struct text t = { message, sizeof message, 0 };
    put(&t, "%s %s\n", verb, name);
    if (t.length + bytes > MESSAGE) {
        complain(a, 413, "this is too long");
        return;
    }
    memcpy(message + t.length, more, bytes);
    for (u32 i = 0; i < COUNT(pending); i++) {
        struct pending *p = &pending[i];
        if (p->request) continue;
        i64 r = send(system_, message, t.length + bytes, now() + 20000ull * MS,
                     MESSAGE);
        if (r < 0) break;
        *p = (struct pending){ r, q->connection, http_life(q->connection),
                               kind };
        a->later = 1;
        return;
    }
    complain(a, 503, "too many requests at the same time");
}

/* An answer begins with + or -, see programs/init.c. */
static void answered(i64 request) {
    i64 got = collect(request, message, MESSAGE);
    for (u32 i = 0; i < COUNT(pending); i++) {
        struct pending *p = &pending[i];
        if (p->request != request) continue;
        p->request = 0;
        struct answer *a = http_answer(p->connection, p->life);
        if (!a) return; /* whoever has asked is gone */
        if (got <= 0)
            complain(a, 504, "init does not answer");
        else {
            a->kind = p->kind;
            memcpy(a->text.at, message + 1, (u64)got - 1);
            a->text.length = (u64)got - 1;
            if (message[0] != '+') {
                a->status = 409;
                a->kind = "text/plain; charset=utf-8";
            }
        }
        http_send(p->connection);
        return;
    }
}

/* ---- the addresses ---- */
#define JSON "application/json"
#define SCRIPT "text/javascript; charset=utf-8"
#define PLAIN "text/plain; charset=utf-8"

static const struct {
    const char *method, *rest; /* what follows /services/NAME */
    const char *kind, *verb;
    const char *make; /* the body, if the request has none of its own */
} addresses[] = {
    { "GET", "/info", JSON, "info", 0 },
    { "GET", "/source", PLAIN, "source", 0 },
    { "GET", "/docs", PLAIN, "make", "docs" },
    { "GET", "/js/import/src", SCRIPT, "make", "import/src" },
    { "GET", "/js/import/doc", PLAIN, "make", "import/doc" },
    { "GET", "/js/eval/doc", PLAIN, "make", "eval/doc" },
    { "POST", "/js/eval", JSON, "eval", 0 },
    { "POST", "/call", JSON, "call", 0 },
    { "POST", "", PLAIN, "install", 0 },
    { "DELETE", "", PLAIN, "remove", 0 },
};

static int is_name(const char *s) {
    size_t n = 0;
    for (; (s[n] >= 'a' && s[n] <= 'z') || (n && s[n] >= '0' && s[n] <= '9') ||
           (n && s[n] == '-'); n++) {}
    return n && n < 24 && !s[n];
}

static void services(const struct request *q, struct answer *a) {
    char name[sizeof q->path];
    const char *path = q->path + sizeof "/services" - 1;
    size_t n = 0;
    if (!*path) {
        ask_init(q, a, JSON, "list", "", 0, 0);
        return;
    }
    for (path++; path[n] && path[n] != '/'; n++) name[n] = path[n];
    name[n] = 0;
    if (!is_name(name)) {
        complain(a, 404, "this is not the name of a service");
        return;
    }
    for (u32 i = 0; i < COUNT(addresses); i++)
        if (same_text(addresses[i].rest, path + n) &&
            same_text(addresses[i].method, q->method)) {
            const char *make = addresses[i].make;
            ask_init(q, a, addresses[i].kind, addresses[i].verb, name,
                     make ? make : (const char *)q->body,
                     make ? (u32)strlen(make) : q->bytes);
            return;
        }
    complain(a, 404, "a service has nothing at this address");
}

static const char first_page[] =
    "<!doctype html><meta charset=utf-8><title>Glimmung</title>"
    "<style>body{font:15px/1.5 system-ui;max-width:640px;margin:48px auto;"
    "padding:0 20px;color-scheme:light dark}</style><h1>Glimmung OS</h1>"
    "<p>This is the HTTP service of the running system. Ask it with"
    "<br><code>tools/glim services</code>";

int route_is_open(const struct request *q) { return same_text(q->path, "/"); }
u8 *route_room(const struct request *q, u32 bytes, u8 *small) {
    return bytes <= SMALL_BODY ? small : 0;
}
void route_room_used(void) {}

void route(const struct request *q, struct answer *a) {
    if (same_text(q->path, "/")) {
        a->kind = "text/html; charset=utf-8";
        put(&a->text, "%s", first_page);
    } else if (same_text(q->path, "/js/eval") && same_text(q->method, "POST"))
        ask_init(q, a, JSON, "eval", "shell", q->body, q->bytes);
    else if (!memcmp(q->path, "/services", 9) &&
             (!q->path[9] || q->path[9] == '/'))
        services(q, a);
    else
        complain(a, 404, "there is nothing at this address");
}

/* ---- the loop ---- */
static u64 ticks_per_ms(void) {
    u64 n = now(), t = ticks();
    rest(10 * MS);
    return (ticks() - t) * MS / (now() - n);
}

i64 program(u64 argument) {
    static char key[65];
    char *memory = (char *)0x10000000;
    char address[20] = "10.0.2.15";
    const char *settings = (const char *)PROGRAM_SETTINGS;
    system_ = (i64)(argument & 0xffffffff);
    driver_signal = (i64)(argument >> 32);
    setting(settings, "address", address, sizeof address);
    setting(settings, "web_key", key, sizeof key);
    if (memory_more(memory, HTTP_MEMORY) || !net_start(address)) return 1;
    http_start(key, memory);
    tcp_start(ticks_per_ms());
    say("services at http://%s:8080/", address);
    for (;;) {
        struct happening h;
        net_look();
        tcp_look();
        /* connections have waiting times of their own */
        if (wait(tcp_is_busy() ? now() + 5 * MS : FOR_EVER, &h)) return 2;
        if (h.kind == REQUEST_HAS_ENDED) answered(h.which);
    }
}
