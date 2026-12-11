#include <stdbool.h>
#include <stdint.h>
#include <lib/mem.h>
#include <core/dev/timer.h>
#include <core/version.h>
#include <core/klog.h>
#include <core/network/net.h>
#include <core/network/tcp.h>
#include <core/network/ipv4.h>
#include <core/services/logger.h>

/* codebase: 0.3.0 */

/* Read big-endian. */
static inline uint16_t be16(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}
static inline uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}
static inline void put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v;
}
static inline void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

/* Internet checksum (RFC 1071). `sum` starts at 0; call again with the
 * accumulated value for a second block. Returns the final checksum
 * (already complemented). For a header-only checksum: csum(0, hdr, hlen)
 * and compare the result to 0. */
static uint32_t csum_accum(uint32_t sum, const uint8_t *p, size_t len) {
    while (len > 1) {
        sum += (uint32_t)be16(p);
        p += 2;
        len -= 2;
    }
    if (len) sum += (uint32_t)p[0] << 8;
    return sum;
}
static uint16_t csum_finish(uint32_t sum) {
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}
static uint16_t csum(const uint8_t *p, size_t len) {
    return csum_finish(csum_accum(0, p, len));
}

/* The ARP cache lives in lib/arp.c; we just need lookup. */
extern const uint8_t *arp_lookup(uint32_t ip);

/*  ICMP  */

#define ICMP_TYPE_ECHO_REPLY   0
#define ICMP_TYPE_ECHO_REQUEST 8

static uint16_t g_icmp_seq;
static uint16_t g_icmp_id;
volatile bool g_icmp_reply_seen;

__attribute__((weak))
void ipv4_on_icmp_echo_reply(uint32_t src_ip, uint16_t seq, uint16_t id) {
    (void)id;
    (void)seq;
    (void)src_ip;
    g_icmp_reply_seen = true;
    //log_write("ipv4.h: ICMP ECHO received: %u.%u.%u.%u seq=%u\n",
    //     (unsigned)(src_ip >> 24), (unsigned)(src_ip >> 16) & 0xFF,
    //     (unsigned)(src_ip >> 8) & 0xFF, (unsigned)(src_ip & 0xFF),
    //     (unsigned)seq);
}

static void icmp_handle(const uint8_t *p, uint16_t len, uint32_t src_ip) {
    if (len < 8) return;
    uint8_t  type = p[0];
    uint8_t  code = p[1];
    uint16_t id   = be16(p + 4);
    uint16_t seq  = be16(p + 6);
    if (code != 0) {
        log_write("ipv4.h: dropped packet, code != 0");
        return;
    }
    if (type == ICMP_TYPE_ECHO_REPLY) {
        //log_write("ipv4.h: ICMP ECHO send: %u.%u.%u.%u seq=%u\n",
        //     (unsigned)(src_ip >> 24), (unsigned)(src_ip >> 16) & 0xFF,
        //     (unsigned)(src_ip >> 8) & 0xFF, (unsigned)(src_ip & 0xFF),
        //     (unsigned)seq);
        ipv4_on_icmp_echo_reply(src_ip, seq, id);
        return;
    }
    log_write("ipv4.h: dropped packet, undefined type");
}

/*  IPv4  */

static void ipv4_close_connection(void) {
    const struct tcp_conn *tc = tcp_current();
    if (tc != NULL) {
        bool closed = tcp_close((struct tcp_conn *)tc);
        (void)closed;
    }
}

void ipv4_handle(const uint8_t *p, uint16_t len, const uint8_t *src_mac) {
    if (len < 20) return;

    uint8_t  ver_ihl = p[0];
    uint8_t  version = ver_ihl >> 4;
    uint8_t  ihl     = (uint8_t)((ver_ihl & 0x0F) * 4);
    if (version != 4 || ihl < 20 || ihl > len) return;

    uint16_t total_len = be16(p + 2);
    if (total_len < ihl || total_len > len) return;

    /* Header checksum must validate to 0 over the header. */
    if (csum(p, ihl) != 0) return;

    /* No fragmentation, no reassembly. Reject anything with MF set or
     * a non-zero fragment offset. */
    uint16_t frag = be16(p + 6);
    if (frag & 0x3FFF) return;

    /* Destination must be ours (or broadcast, which we don't handle yet). */
    uint32_t dst = be32(p + 16);
    if (dst != net_our_ip()) return;

    uint8_t proto = p[9];
    const uint8_t *payload = p + ihl;
    uint16_t       plen    = (uint16_t)(total_len - ihl);
    uint32_t       src     = be32(p + 12);

    switch (proto) {
        case IPV4_PROTO_ICMP:
            icmp_handle(payload, plen, src);
            break;
        case IPV4_PROTO_TCP:
            if (!SYM_USE_HTTP) ipv4_close_connection();
            tcp_handle(payload, plen, src, src_mac);
            break;
        default:
            log_write("ipv4.h: undefined proto %u, dropping...\n", (unsigned)proto);
            break;
    }
}



/* Build and send an ICMP echo request (type 8, code 0). */
bool ipv4_send_icmp_echo(uint32_t dst_ip, uint16_t seq) {
    const uint8_t *dst_mac = arp_lookup(dst_ip);
    if (!dst_mac) return false;    /* caller should ARP first */

    /* Frame: Ethernet(14) + IP(20) + ICMP(8) + payload(0) = 42, pad to 60. */
    uint8_t frame[60];
    memset(frame, 0, sizeof frame);

    /* Ethernet */
    memcpy(frame, dst_mac, 6);
    memcpy(frame + 6, net_our_mac(), 6);
    frame[12] = 0x08; frame[13] = 0x00;

    /* IP header at offset 14 */
    uint8_t *ip = frame + 14;
    ip[0] = 0x45;                                /* version 4, IHL 5 */
    ip[1] = 0x00;                                /* DSCP/ECN */
    put_be16(ip + 2, 28);                        /* total len = 20 + 8 */
    put_be16(ip + 4, (uint16_t)(++g_icmp_seq));  /* id (unused by ICMP here) */
    put_be16(ip + 6, 0);                         /* flags/frag */
    ip[8]  = 64;                                 /* TTL */
    ip[9]  = IPV4_PROTO_ICMP;
    put_be16(ip + 10, 0);                        /* checksum placeholder */
    put_be32(ip + 12, net_our_ip());             /* src */
    put_be32(ip + 16, dst_ip);                   /* dst */
    put_be16(ip + 10, csum(ip, 20));             /* checksum */

    /* ICMP echo request at offset 34 */
    uint8_t *icmp = frame + 34;
    icmp[0] = ICMP_TYPE_ECHO_REQUEST;
    icmp[1] = 0x00;
    put_be16(icmp + 2, 0);                       /* checksum placeholder */
    put_be16(icmp + 4, g_icmp_id);               /* id */
    put_be16(icmp + 6, seq);
    put_be16(icmp + 2, csum(icmp, 8));           /* checksum */

    return net_send(frame, sizeof frame);
}
