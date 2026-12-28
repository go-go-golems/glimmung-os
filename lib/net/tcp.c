/* tcp.c — see tcp.h.
 *
 * Every byte that one side sends has a number. The other side confirms by
 * naming the number that it expects next. Whoever sends keeps the bytes until
 * they are confirmed. The beginning and the end of a connection, SYN and FIN,
 * are counted like bytes, so they are confirmed and repeated like them. */
#include "tcp.h"
#include "frames.h"
#include "../../arch/x86_64/cpu.h"

enum { FIN = 1, SYN = 2, RST = 4, PUSH = 8, ACK = 16 };
enum {
    HEADER = 20,
    MOST = 1460,        /* bytes in one message, so that it fits a frame */
    WINDOW = 32 * MOST, /* half of the adapter's buffers */
    FIRST_WAIT = 200,   /* ms, until a message counts as lost */
    LONGEST_WAIT = 3200,
    /* ms without any news. The other side doubles its waiting time with each
     * loss, too: QEMU has been seen to wait for more than 10 seconds. */
    PATIENCE = 30000
};

static struct connection {
    enum { FREE, OPENING, OPEN } state;
    struct peer peer;
    u16 port;

    u32 expected; /* the number of the byte that should arrive next */
    int owe;      /* we have to confirm something */
    int all_said; /* the other side has sent its end */

    /* Our answer. Positions in it count from 0, and the end has the position
     * after the last byte. */
    const u8 *piece[2];
    u32 piece_bytes[2], bytes;
    int answering;
    u32 first;     /* the number of position 0 */
    u32 confirmed; /* the other side has everything before this position */
    u32 next;      /* what we send next */
    u32 farthest;  /* we have already been here, before a loss */
    u32 most;      /* bytes that the other side takes in one message */
    u32 window;    /* and altogether, before it confirms */

    u32 repeated;   /* the same confirmation, so often in a row */
    u32 wait;       /* ms, before we send again */
    u64 sent, news; /* when we began to wait, and when something came */
} connections[CONNECTIONS];

static u64 millisecond;
u32 tcp_lose;

void tcp_start(u64 ticks_per_ms) {
    millisecond = ticks_per_ms;
    memset(connections, 0, sizeof connections);
}

static int lost(void) {
    static u32 count;
    return tcp_lose && ++count % tcp_lose == 0;
}

/* m is a message in net_room() with its data in place */
static void send(const struct peer *to, u8 *m, u32 port, u32 number,
                 u32 expected, u32 flags, u32 header, u32 bytes) {
    set16(m, http_port);
    set16(m + 2, port);
    set32(m + 4, number);
    set32(m + 8, expected);
    m[12] = (u8)(header / 4 << 4);
    m[13] = (u8)flags;
    set16(m + 14, WINDOW);
    set32(m + 16, 0); /* the sum, and a field that nobody uses */
    set16(m + 16, net_tcp_sum(to, m, header + bytes));
    if (!lost()) net_send(to, IP_TCP, header + bytes);
}

/* Sends what is at c->next, at most bytes. 0: the adapter has no room. */
static int send_next(struct connection *c, u32 bytes) {
    u8 *m = net_room();
    if (!m) return 0;
    u32 header = HEADER, flags = ACK, number = c->first + c->next;
    if (c->state == OPENING) {
        flags |= SYN;
        number--;
        set32(m + HEADER, 2 << 24 | 4 << 16 | MOST); /* option 2, 4 bytes */
        header += 4;
    }
    for (u32 done = 0; done < bytes;) {
        u32 from = c->next + done, second = from >= c->piece_bytes[0];
        if (second) from -= c->piece_bytes[0];
        u32 n = MIN(bytes - done, c->piece_bytes[second] - from);
        memcpy(m + header + done, c->piece[second] + from, n);
        done += n;
    }
    c->next += bytes;
    if (c->answering && c->next == c->bytes) {
        flags |= FIN | PUSH;
        c->next++;
    }
    send(&c->peer, m, c->port, number, c->expected, flags, header, bytes);
    if (c->next > c->farthest) c->farthest = c->next;
    c->owe = 0;
    return 1;
}

/* Everything that may be sent now. There is no control of congestion: between
 * us and the other side is a cable and nothing else. */
static void send_more(struct connection *c) {
    u32 end = c->bytes + 1;
    while (c->answering && c->state == OPEN && c->next < end) {
        u32 flying = c->next - c->confirmed, window = MIN(c->window, WINDOW);
        u32 n = MIN(c->bytes - MIN(c->next, c->bytes), c->most);
        if (flying >= window && window) break;
        if (!window) {
            /* It has no room. Its message that there is some can get lost, so
             * we ask with a single byte from time to time. */
            if (flying || ticks() - c->sent < c->wait * millisecond) break;
            n = MIN(n, 1);
        } else
            n = MIN(n, window - flying);
        if (!flying) c->sent = ticks();
        if (!send_next(c, n)) break;
    }
    if (c->owe) {
        /* a confirmation alone: a message without bytes */
        u8 *m = net_room();
        if (!m) return;
        send(&c->peer, m, c->port, c->first + c->next, c->expected, ACK, HEADER,
             0);
        c->owe = 0;
    }
}

static void refuse(const struct peer *to, u32 port, u32 number, u32 expected) {
    u8 *m = net_room();
    if (m) send(to, m, port, number, expected, RST | ACK, HEADER, 0);
}

static void give_up(struct connection *c) {
    refuse(&c->peer, c->port, c->first + c->next, c->expected);
    c->state = FREE;
}

void tcp_look(void) {
    for (struct connection *c = connections; c < connections + CONNECTIONS;
         c++) {
        if (c->state == FREE) continue;
        u64 now = ticks();
        if (now - c->news > PATIENCE * millisecond) {
            give_up(c);
            continue;
        }
        int waiting = c->state == OPENING || c->next != c->confirmed;
        if (waiting && now - c->sent > c->wait * millisecond) {
            /* no confirmation: once more from the last confirmed byte */
            c->next = c->confirmed;
            c->sent = now;
            c->wait = MIN(c->wait * 2, LONGEST_WAIT);
            if (c->state == OPENING) send_next(c, 0);
        }
        send_more(c);
        if (c->answering && c->confirmed == c->bytes + 1 && c->all_said &&
            !c->owe)
            c->state = FREE;
    }
}

void tcp_answer(u32 connection, const void *head, u32 head_bytes,
                const void *body, u32 body_bytes) {
    struct connection *c = &connections[connection];
    c->piece[0] = head;
    c->piece[1] = body;
    c->piece_bytes[0] = head_bytes;
    c->piece_bytes[1] = body_bytes;
    c->bytes = head_bytes + body_bytes;
    c->answering = 1;
}

int tcp_is_busy(void) {
    for (u32 i = 0; i < CONNECTIONS; i++)
        if (connections[i].state != FREE) return 1;
    return 0;
}

int tcp_still_sends(const void *body) {
    for (u32 i = 0; i < CONNECTIONS; i++)
        if (connections[i].state != FREE && connections[i].answering &&
            connections[i].piece[1] == body)
            return 1;
    return 0;
}

/* ---- what arrives ---- */
static struct connection *known(const struct peer *from, u32 port) {
    for (u32 i = 0; i < CONNECTIONS; i++) {
        struct connection *c = &connections[i];
        if (c->state != FREE && c->port == port &&
            c->peer.address == from->address)
            return c;
    }
    return 0;
}

static void open_connection(struct connection *c, const struct peer *from,
                            const u8 *m, u32 header, u32 port) {
    *c = (struct connection){
        .state = OPENING,
        .peer = *from,
        .port = (u16)port,
        .expected = get32(m + 4) + 1,
        .first = (u32)ticks(), /* old messages must not fit by accident */
        .most = 536,           /* if it does not say anything else */
        .window = get16(m + 14),
        .wait = FIRST_WAIT,
        .sent = ticks(),
        .news = ticks(),
    };
    /* options: a kind and a length, except for 0, the end, and 1, a filler */
    for (u32 i = HEADER; i + 4 <= header && m[i];
         i += m[i] == 1 ? 1 : MIN(m[i + 1] ? m[i + 1] : 1, header))
        if (m[i] == 2) c->most = MIN(get16(m + i + 2), MOST);
    http_begin((u32)(c - connections));
    send_next(c, 0);
}

static void take_confirmation(struct connection *c, u32 number, u32 window,
                              int empty) {
    u32 fresh = number - c->first - c->confirmed;
    if (fresh > c->farthest - c->confirmed) return; /* we never sent that */
    c->state = OPEN;
    if (fresh) {
        c->confirmed += fresh;
        if (c->next < c->confirmed) c->next = c->confirmed;
        c->repeated = 0;
        c->wait = FIRST_WAIT;
        c->sent = ticks();
    } else if (empty && window == c->window && c->next != c->confirmed &&
               ++c->repeated == 3)
        /* It confirms the same again for each message that arrives after a gap.
         * After three of them we do not wait any longer (RFC 5681, 3.2). */
        c->next = c->confirmed;
    c->window = window;
}

void tcp_take(const struct peer *from, const u8 *m, u32 bytes) {
    if (bytes < HEADER || net_tcp_sum(from, m, bytes)) return;
    /* QEMU repeats its first message only after 6 seconds. We do not want to
     * test that */
    if (!(m[13] & SYN) && lost()) return;
    u32 port = get16(m), number = get32(m + 4), flags = m[13],
        header = (m[12] >> 4) * 4u;
    if (header < HEADER || header > bytes) return;
    const u8 *data = m + header;
    bytes -= header;
    struct connection *c = known(from, port);

    if (get16(m + 2) != http_port || (!c && !(flags & SYN))) {
        /* nobody here, or not any more */
        if (!(flags & RST))
            refuse(from, port, get32(m + 8),
                   number + bytes + (flags & (SYN | FIN) ? 1 : 0));
        return;
    }
    if (flags & RST) {
        if (c && number == c->expected) c->state = FREE;
        return;
    }
    if (flags & SYN) {
        /* our answer to the first one may have been lost, or the other side
         * uses an old port once more: both begin afresh */
        for (u32 i = 0; i < CONNECTIONS && !c; i++)
            if (connections[i].state == FREE) c = &connections[i];
        if (c) open_connection(c, from, m, header, port);
        return; /* without room for it, it will try again */
    }
    c->news = ticks();
    if (flags & ACK)
        take_confirmation(c, get32(m + 8), get16(m + 14),
                          !bytes && !(flags & FIN));
    if (c->state != OPEN) return;
    if (bytes || flags & FIN) {
        /* A part that we have already is skipped. After a gap nothing is kept:
         * the other side sends it again. */
        u32 old = c->expected - number;
        c->owe = 1;
        if (old <= bytes && !c->all_said) {
            c->expected += bytes - old;
            if (bytes > old) http_take((u32)(c - connections), data + old,
                                       bytes - old);
            if (flags & FIN) {
                c->expected++;
                c->all_said = 1;
                /* it will not say any more, and we have nothing to answer */
                if (!c->answering) give_up(c);
            }
        }
    }
    if (c->state != FREE) send_more(c);
}
