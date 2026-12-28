/* net.c — see net.h. ARP is RFC 826, IP is RFC 791 and the echo is RFC 792. */
#include "net.h"
#include "frames.h"
#include "tcp.h"

enum { ETHERNET = 14, IP = 20 }; /* bytes of their headers */
enum { KIND_IP = 0x0800, KIND_ARP = 0x0806 };

static u32 our_address;

int net_start(const char *address) {
    u32 n = 0, parts = 1, digits = 0;
    our_address = 0;
    for (const char *c = address; *c; c++) {
        if (*c >= '0' && *c <= '9') {
            n = n * 10 + (u32)(*c - '0');
            digits++;
        } else if (*c == '.' && digits) {
            our_address = our_address << 8 | n;
            n = digits = 0;
            parts++;
        } else
            return 0;
        if (n > 255 || digits > 3) return 0;
    }
    our_address = our_address << 8 | n;
    return parts == 4 && digits;
}

/* All numbers of 16 bits are added, and what does not fit into 16 bits is added
 * again at the bottom. The receiver adds the result as well and must get all
 * ones. */
static u32 add_up(const u8 *b, u32 bytes, u32 sum) {
    for (; bytes > 1; b += 2, bytes -= 2) sum += get16(b);
    if (bytes) sum += (u32)b[0] << 8;
    return sum;
}
static u16 finish(u32 sum) {
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return (u16)~sum;
}

u16 net_tcp_sum(const struct peer *other, const u8 *message, u32 bytes) {
    /* it includes the addresses, so that a message at the wrong computer is
     * noticed */
    u32 sum = (our_address >> 16) + (our_address & 0xffff) +
              (other->address >> 16) + (other->address & 0xffff) + IP_TCP +
              bytes;
    return finish(add_up(message, bytes, sum));
}

static u8 *begin_frame(u8 *f, const u8 *to, u32 kind) {
    memcpy(f, to, 6);
    memcpy(f + 6, ethernet_address, 6);
    set16(f + 12, kind);
    return f + ETHERNET;
}

u8 *net_room(void) {
    u8 *f = ethernet_room();
    return f ? f + ETHERNET + IP : 0;
}

void net_send(const struct peer *to, u32 kind, u32 bytes) {
    u8 *ip = begin_frame(ethernet_room(), to->hardware, KIND_IP);
    memset(ip, 0, IP);
    ip[0] = 4 << 4 | IP / 4; /* version, and its length in words */
    set16(ip + 2, IP + bytes);
    set16(ip + 6, 1 << 14); /* do not cut it into pieces */
    ip[8] = 64;             /* over so many routers at most */
    ip[9] = (u8)kind;
    set32(ip + 12, our_address);
    set32(ip + 16, to->address);
    set16(ip + 10, finish(add_up(ip, IP, 0)));
    ethernet_send(ETHERNET + IP + bytes);
}

/* "Who has this address?" */
static void answer_arp(const u8 *a, u32 bytes) {
    enum { ARP = 28, ASK = 1, REPLY = 2 };
    if (bytes < ARP || get16(a + 6) != ASK || get32(a + 24) != our_address)
        return;
    u8 *f = ethernet_room();
    if (!f) return;
    u8 *r = begin_frame(f, a + 8, KIND_ARP);
    memcpy(r, a, 6); /* the kinds and lengths of addresses */
    set16(r + 6, REPLY);
    memcpy(r + 8, ethernet_address, 6);
    set32(r + 14, our_address);
    memcpy(r + 18, a + 8, 10); /* and the one who asks */
    ethernet_send(ETHERNET + ARP);
}

/* what "ping" sends */
static void answer_echo(const struct peer *from, const u8 *m, u32 bytes) {
    enum { ASK = 8 };
    u8 *r = bytes >= 8 && bytes <= NET_MOST && m[0] == ASK ? net_room() : 0;
    if (!r) return;
    memcpy(r, m, bytes);
    r[0] = 0;
    set16(r + 2, 0);
    set16(r + 2, finish(add_up(r, bytes, 0)));
    net_send(from, IP_ECHO, bytes);
}

static void take_ip(const u8 *f, u32 bytes) {
    const u8 *ip = f + ETHERNET;
    if (bytes < ETHERNET + IP) return;
    u32 head = (ip[0] & 15u) * 4, all = get16(ip + 2);
    /* a short frame is filled up, so it can be longer than the message */
    if (ip[0] >> 4 != 4 || head < IP || all < head || all > bytes - ETHERNET ||
        finish(add_up(ip, head, 0)) || get32(ip + 16) != our_address ||
        get16(ip + 6) & 0x3fff) /* a piece of a longer message */
        return;
    struct peer from = { .address = get32(ip + 12) };
    memcpy(from.hardware, f + 6, 6);
    if (ip[9] == IP_ECHO) answer_echo(&from, ip + head, all - head);
    if (ip[9] == IP_TCP && all - head >= 4 &&
        !frame_for_others(f, bytes, get16(ip + head + 2)))
        tcp_take(&from, ip + head, all - head);
}

void net_look(void) {
    const u8 *f;
    u32 bytes;
    while ((f = ethernet_receive(&bytes))) {
        if (bytes < ETHERNET) continue;
        if (get16(f + 12) == KIND_ARP)
            answer_arp(f + ETHERNET, bytes - ETHERNET);
        if (get16(f + 12) == KIND_IP) take_ip(f, bytes);
    }
}
