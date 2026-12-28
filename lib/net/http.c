/* http.c — see http.h */
#include "http.h"
#include "tcp.h"

enum { HEAD = 4096, TEXT = 64 << 10 };

/* what we know of the request on each connection */
static struct visitor {
    enum { IN_HEAD, IN_BODY, PUT_OFF, ANSWERED } state;
    u32 life; /* counts the connections that this place has had */
    u32 got; /* bytes of the part that is arriving */
    char *head, *text;
    u8 *small, *room; /* room: where the body goes */
    struct request request;
    struct answer answer;
    char reply[1024];
} visitors[CONNECTIONS];
static char the_key[65];

_Static_assert(HEAD + TEXT + SMALL_BODY <= HTTP_EACH && CONNECTIONS == 16,
               "http.h says how much memory");
void http_start(const char *key, void *memory) {
    memcpy(the_key, key, MIN(strlen(key), sizeof the_key - 1));
    for (u32 i = 0; i < CONNECTIONS; i++) {
        visitors[i].head = (char *)memory + i * (u64)HTTP_EACH;
        visitors[i].text = visitors[i].head + HEAD;
        visitors[i].small = (u8 *)visitors[i].text + TEXT;
    }
}

void http_begin(u32 connection) {
    struct visitor *v = &visitors[connection];
    v->state = IN_HEAD;
    v->got = 0;
    v->life++;
}

u32 http_life(u32 connection) { return visitors[connection].life; }

static const char *meaning(u32 status) {
    switch (status) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 409: return "Conflict";
    case 413: return "Content Too Large";
    }
    return "Error";
}

static void reply(struct visitor *v) {
    struct answer *a = &v->answer;
    if (!a->body) {
        a->body = a->text.at;
        a->bytes = (u32)a->text.length;
    }
    struct text t = { v->reply, sizeof v->reply, 0 };
    put(&t,
        "HTTP/1.1 %u %s\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "Connection: close\r\n",
        a->status, meaning(a->status), a->kind, a->bytes);
    if (a->more) put(&t, "%s\r\n", a->more);
    put(&t, "\r\n");
    v->state = ANSWERED;
    tcp_answer((u32)(v - visitors), t.at, (u32)t.length, a->body, a->bytes);
}

static void begin_answer(struct visitor *v, u32 status) {
    v->text[0] = 0;
    v->answer = (struct answer){ .status = status,
                                 .kind = "text/plain; charset=utf-8",
                                 .text = { v->text, TEXT, 0 } };
}

struct answer *http_answer(u32 connection, u32 life) {
    struct visitor *v = &visitors[connection];
    return v->state == PUT_OFF && v->life == life ? &v->answer : 0;
}
void http_send(u32 connection) { reply(&visitors[connection]); }

static void turn_away(struct visitor *v, u32 status, const char *why) {
    begin_answer(v, status);
    put(&v->answer.text, "%s\n", why);
    reply(v);
}

/* ---- the head of a request: lines, and an empty one at the end ---- */

/* Copies up to the character end, which has to come in this line, and returns
 * what is behind it. 0: it does not come, or there is too little room. */
static const char *part(const char *from, char end, char *to, size_t room) {
    size_t n = 0;
    while (from[n] && from[n] != end && from[n] != '\r') n++;
    if (from[n] != end || n >= room) return 0;
    memcpy(to, from, n);
    to[n] = 0;
    return from + n + 1;
}

/* the value of a header, or 0. Its name may be written in large letters. */
static const char *header(const char *head, const char *name) {
    for (const char *line = head; *line; line++) {
        if (line != head && line[-1] != '\n') continue;
        size_t i = 0;
        while (name[i] && (line[i] | 32) == name[i]) i++;
        if (name[i] || line[i] != ':') continue;
        for (i++; line[i] == ' '; i++) {}
        return line + i;
    }
    return 0;
}

static int has_key(const char *head) {
    const char *k = header(head, "glimmung-key");
    size_t n = strlen(the_key);
    /* the head ends with an empty line, so there are bytes to compare */
    return k && n && strlen(k) > n && !memcmp(k, the_key, n) && k[n] == '\r';
}

static void head_is_there(struct visitor *v) {
    struct request *q = &v->request;
    *q = (struct request){ 0 };
    char target[sizeof q->path + sizeof q->query];
    const char *c = part(v->head, ' ', q->method, sizeof q->method);
    if (!c || !part(c, ' ', target, sizeof target)) {
        turn_away(v, 400, "this is not a request that I can read");
        return;
    }
    const char *query = part(target, '?', q->path, sizeof q->path);
    if (query)
        memcpy(q->query, query, MIN(strlen(query), sizeof q->query - 1));
    else
        memcpy(q->path, target, MIN(strlen(target), sizeof q->path - 1));

    if (!route_is_open(q) && !has_key(v->head)) {
        turn_away(v, 403, "the key is missing or wrong");
        return;
    }
    u64 bytes = 0;
    const char *length = header(v->head, "content-length");
    while (length && *length >= '0' && *length <= '9' && bytes < 1u << 31)
        bytes = bytes * 10 + (u64)(*length++ - '0');
    if (header(v->head, "transfer-encoding")) {
        turn_away(v, 400, "please say how long the body is");
        return;
    }
    v->room = bytes ? route_room(q, (u32)MIN(bytes, ~0u), v->small) : 0;
    if (bytes && !v->room) {
        turn_away(v, 413, "there is no room for this body");
        return;
    }
    q->body = v->room;
    q->bytes = (u32)bytes;
    v->state = IN_BODY;
    v->got = 0;
}

void http_take(u32 connection, const u8 *bytes, u32 n) {
    struct visitor *v = &visitors[connection];
    while (n && v->state == IN_HEAD) {
        if (v->got == HEAD - 1) {
            turn_away(v, 400, "the head of this request is too long");
            return;
        }
        v->head[v->got++] = (char)*bytes++;
        n--;
        v->head[v->got] = 0;
        if (v->got >= 4 && !memcmp(v->head + v->got - 4, "\r\n\r\n", 4))
            head_is_there(v);
    }
    if (v->state != IN_BODY) return; /* what follows an answer is ignored */
    n = MIN(n, v->request.bytes - v->got);
    memcpy(v->room + v->got, bytes, n);
    v->got += n;
    if (n && v->room != v->small) route_room_used();
    if (v->got < v->request.bytes) return;
    begin_answer(v, 200);
    v->request.connection = connection;
    route(&v->request, &v->answer);
    if (v->answer.later)
        v->state = PUT_OFF;
    else
        reply(v);
}

/* ---- the query: key=value&key=value ---- */
static u32 digit(char c) {
    return c >= '0' && c <= '9' ? (u32)(c - '0') : ((u32)c | 32) - 'a' + 10;
}

int query_text(const struct request *q, const char *key, char *value,
               size_t room) {
    size_t k = strlen(key);
    for (const char *c = q->query; *c;) {
        int found = !memcmp(c, key, MIN(k, strlen(c))) && strlen(c) > k &&
                    c[k] == '=';
        if (found) c += k + 1;
        size_t n = 0;
        for (; *c && *c != '&'; c++) {
            char letter = *c == '+' ? ' ' : *c;
            /* %41 stands for the byte 0x41 */
            if (*c == '%' && digit(c[1]) < 16 && digit(c[2]) < 16) {
                letter = (char)(digit(c[1]) << 4 | digit(c[2]));
                c += 2;
            }
            if (found && n + 1 < room) value[n++] = letter;
        }
        if (found) {
            value[n] = 0;
            return 1;
        }
        if (*c) c++;
    }
    return 0;
}

u64 query_number(const struct request *q, const char *key, u32 base,
                 u64 otherwise) {
    char text[32];
    if (!query_text(q, key, text, sizeof text)) return otherwise;
    u64 n = 0;
    for (const char *c = text; digit(*c) < base; c++) n = n * base + digit(*c);
    return n;
}
