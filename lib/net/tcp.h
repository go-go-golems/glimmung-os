/* tcp.h — connections: bytes that arrive complete and in order, although the
 * network may lose, repeat or exchange messages (RFC 9293).
 *
 * This TCP can do what a small web server needs and no more. The other side
 * opens a connection and sends a request, we send one answer and close it. The
 * whole answer has to be in memory until it has arrived, so nothing is copied
 * for the case that it must be sent again. */
#pragma once
#include "net.h"

enum { CONNECTIONS = 16 };

void tcp_start(u64 ticks_per_ms);
/* a message that has arrived */
void tcp_take(const struct peer *from, const u8 *message, u32 bytes);
/* Sends what can be sent, and again what was probably lost. */
void tcp_look(void);
/* Sends these two pieces, one after the other, and closes the connection. */
void tcp_answer(u32 connection, const void *head, u32 head_bytes,
                const void *body, u32 body_bytes);

/* 1 if there is a connection, so tcp_look() has something to look after */
int tcp_is_busy(void);
/* 1 if this piece is a part of an answer that has not arrived yet */
int tcp_still_sends(const void *body);

/* http.c has these. A new connection begins, and bytes have arrived on it. All
 * of them have to be dealt with at once. */
void http_begin(u32 connection);
void http_take(u32 connection, const u8 *bytes, u32 n);

/* For tests: every n-th message gets lost, whichever way it goes. 0: none. */
extern u32 tcp_lose;
