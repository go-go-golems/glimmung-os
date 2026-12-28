/* http.h — requests from a workstation and the answers to them (RFC 9112).
 *
 * Whoever may ask here owns the machine. So every request has to carry a key,
 * which tools/build.sh makes up and writes onto the card. It is in a header of
 * our own. A foreign page in the developer's browser could send requests here
 * as well, but not with this header: the browser would ask us first whether we
 * agree, and we never do. */
#pragma once
#include "../base/base.h"

struct request {
    char method[8];
    char path[64];
    char query[512]; /* what follows the "?" */
    const u8 *body;
    u32 bytes;
    u32 connection; /* for http_answer() */
};

struct answer {
    u32 status;
    const char *kind; /* of content, for "Content-Type" */
    const char *more; /* another header line, or 0 */
    const void *body;
    u32 bytes;
    struct text text; /* if body is 0, this is it: 64 KiB of room */
    /* The answer is not known yet. Say http_answer() when it is there. */
    int later;
};

/* memory: HTTP_MEMORY bytes for the requests. */
enum { SMALL_BODY = 60 << 10, HTTP_EACH = 128 << 10 };
#define HTTP_MEMORY (HTTP_EACH * 16ul)
void http_start(const char *key, void *memory);

/* The answer to a request that was put off, or 0: whoever has asked is gone.
 * life is what http_life() said when it came. Fill it in and send it. */
struct answer *http_answer(u32 connection, u32 life);
u32 http_life(u32 connection);
void http_send(u32 connection);

/* The value of "key=value" in the query. 1 if found. */
int query_text(const struct request *q, const char *key, char *value,
               size_t room);
/* The same for a number, or otherwise if there is none. */
u64 query_number(const struct request *q, const char *key, u32 base,
                 u64 otherwise);

/* ---- routes.c has these ---- */
/* 1 if this may be asked without the key */
int route_is_open(const struct request *q);
/* Where a body of this size may be written to, or 0: nowhere. small has room
 * for SMALL_BODY bytes and belongs to this request alone. */
u8 *route_room(const struct request *q, u32 bytes, u8 *small);
/* another part of that body has been written there */
void route_room_used(void);
void route(const struct request *q, struct answer *a);
