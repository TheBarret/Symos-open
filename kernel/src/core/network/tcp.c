#include <stdbool.h>
#include <stdint.h>
#include <lib/mem.h>
#include <core/network/arp.h>
#include <core/network/net.h>
#include <core/network/tcp.h>
#include <core/network/ipv4.h>
#include <core/network/http.h>
#include <core/dev/timer.h>
#include <core/klog.h>
#include <core/services/logger.h>

/* codebase: 0.3.0 */

/* TCP flags */
#define TCP_FIN 0x01
#define TCP_SYN 0x02
#define TCP_RST 0x04
#define TCP_PSH 0x08
#define TCP_ACK 0x10
#define TCP_URG 0x20

/* Wire offsets into a TCP header. */
#define T_SRC_PORT   0
#define T_DST_PORT   2
#define T_SEQ        4
#define T_ACK        8
#define T_OFF_FLAGS  12
#define T_WINDOW     14
#define T_CSUM       16
#define T_URG        18
#define T_HDR_MIN    20

/* Pseudo-header fields for the TCP checksum. */
#define TCP_PSEUDO_LEN 12   /* src IP + dst IP + 0 + proto + TCP len */

static struct tcp_conn g_conn;

/* helpers */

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

static uint32_t csum_accum(uint32_t sum, const uint8_t *p, size_t len) {
    while (len > 1) { sum += be16(p); p += 2; len -= 2; }
    if (len) sum += (uint32_t)p[0] << 8;
    return sum;
}
static uint16_t csum_finish(uint32_t sum) {
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)~sum;
}

/* TCP checksum over pseudo-header + header + payload. */
static uint16_t tcp_checksum(uint32_t src_ip, uint32_t dst_ip,
                             const uint8_t *tcp, uint16_t tcp_len) {
    uint32_t sum = 0;
    uint8_t pseudo[TCP_PSEUDO_LEN];
    put_be32(pseudo + 0, src_ip);
    put_be32(pseudo + 4, dst_ip);
    pseudo[8]  = 0;
    pseudo[9]  = IPV4_PROTO_TCP;
    put_be16(pseudo + 10, tcp_len);
    sum = csum_accum(sum, pseudo, TCP_PSEUDO_LEN);
    sum = csum_accum(sum, tcp, tcp_len);
    return csum_finish(sum);
}

/* frame build + send */

/* Build Ethernet + IPv4 + TCP with `payload` and send it. src/dst are
 * derived from the connection and the supplied dst_mac. */
static bool tcp_send_segment(struct tcp_conn *c, uint8_t flags, const void *payload, uint16_t payload_len) {
    uint16_t tcp_len  = (uint16_t)(T_HDR_MIN + payload_len);
    uint16_t ip_len   = (uint16_t)(20 + tcp_len);
    uint16_t frame_len = (uint16_t)(14 + ip_len);
    if (frame_len > NET_FRAME_MAX) return false;

    uint8_t frame[NET_FRAME_MAX];
    memset(frame, 0, frame_len);

    /* Ethernet */
    memcpy(frame, c->client_mac, 6);
    memcpy(frame + 6, net_our_mac(), 6);
    frame[12] = 0x08; frame[13] = 0x00;

    /* IPv4 */
    uint8_t *ip = frame + 14;
    ip[0] = 0x45;
    put_be16(ip + 2, ip_len);
    put_be16(ip + 4, 0);
    put_be16(ip + 6, 0);
    ip[8] = 64;
    ip[9] = IPV4_PROTO_TCP;
    put_be16(ip + 10, 0);
    put_be32(ip + 12, net_our_ip());
    put_be32(ip + 16, c->client_ip);

    /* TCP */
    uint8_t *tcp = ip + 20;
    put_be16(tcp + T_SRC_PORT, c->local_port);
    put_be16(tcp + T_DST_PORT, c->client_port);
    put_be32(tcp + T_SEQ, c->our_seq);
    put_be32(tcp + T_ACK, c->client_seq);
    tcp[T_OFF_FLAGS] = (uint8_t)((T_HDR_MIN / 4) << 4);
    tcp[T_OFF_FLAGS + 1] = flags;
    put_be16(tcp + T_WINDOW, TCP_RX_BUF_SIZE);
    put_be16(tcp + T_CSUM, 0);
    put_be16(tcp + T_URG, 0);

    if (payload_len) memcpy(tcp + T_HDR_MIN, payload, payload_len);

    /* Checksums: TCP first (needs IPs), then IPv4 (over ip header only). */
    put_be16(tcp + T_CSUM,
             tcp_checksum(net_our_ip(), c->client_ip, tcp, tcp_len));

    uint32_t ip_sum = 0;
    ip_sum = csum_accum(ip_sum, ip, 20);
    put_be16(ip + 10, csum_finish(ip_sum));

    /* Advance our_seq only after a successful queue/send. A failed
     * net_send must not consume sequence space (#26). */
    if (!net_send(frame, frame_len))
        return false;

    uint32_t advance = payload_len;
    if (flags & TCP_SYN) advance += 1;
    if (flags & TCP_FIN) advance += 1;
    c->our_seq += advance;
    return true;
}

/* public */

bool tcp_send_chunked(struct tcp_conn *c, const char *data, uint16_t len) {
    const uint16_t MSS = NET_TCP_MSS;   /* safe under MTU minus headers */
    while (len > 0) {
        uint16_t chunk = len > MSS ? MSS : len;
        if (!tcp_send_bytes(c, data, chunk))
            return false;
        data += chunk;
        len -= chunk;
    }
    return true;
}

bool tcp_send_bytes(struct tcp_conn *c, const void *data, uint16_t len) {
    if (!c || c->state != TCP_STATE_ESTABLISHED) return false;
    return tcp_send_segment(c, TCP_ACK | TCP_PSH, data, len);
}

bool tcp_close(struct tcp_conn *c) {
    if (!c || c->state == TCP_STATE_CLOSED) return false;
    tcp_send_segment(c, TCP_ACK | TCP_FIN, 0, 0);
    c->state = TCP_STATE_CLOSED;
    return true;
}

const struct tcp_conn *tcp_current(void) {
    return g_conn.state == TCP_STATE_CLOSED ? 0 : &g_conn;
}

/* resetter */

static void tcp_reset_slot(struct tcp_conn *c) {
    c->state = TCP_STATE_CLOSED;
    c->rx_len = 0;
    c->synack_retries = 0;
    c->synack_sent_ms = 0;
}


/* poller */

void tcp_poll(void) {
    uint64_t now = uptime_ms();
    if (g_conn.state == TCP_STATE_CLOSED) return;

    if (g_conn.state == TCP_STATE_SYN_RCVD) {
        if (now - g_conn.last_active_ms > TCP_IDLE_MS) {
            log_write("tcp: syn_rcvd timed out, resetting slot\n");
            tcp_reset_slot(&g_conn);
            return;
        }
        if (g_conn.synack_retries < TCP_SYNACK_MAX_RT &&
            now - g_conn.synack_sent_ms >= TCP_SYNACK_RTO_MS) {
            /* Temporarily rewind our_seq to resend SYN-ACK cleanly. */
            uint32_t saved_seq = g_conn.our_seq;
            g_conn.our_seq = g_conn.our_isn;
            if (tcp_send_segment(&g_conn, TCP_SYN | TCP_ACK, 0, 0)) {
                g_conn.synack_sent_ms = now;
                g_conn.synack_retries++;
            } else {
                g_conn.our_seq = saved_seq;
            }
        }
        return;
    }

    if (g_conn.state == TCP_STATE_ESTABLISHED &&
        now - g_conn.last_active_ms > TCP_IDLE_MS) {
        log_write("tcp: idle slot closed\n");
        tcp_close(&g_conn);
        tcp_reset_slot(&g_conn);
    }
}

/* handle one segment */

void tcp_handle(const uint8_t *p, uint16_t len, uint32_t src_ip, const uint8_t *src_mac) {

    if (len < T_HDR_MIN) return;

    /* Verify TCP checksum before any connection-state mutation (#31).
     * `len` is the IPv4 payload length (not the Ethernet frame length). */
    if (tcp_checksum(src_ip, net_our_ip(), p, len) != 0) {
        static bool warned;
        if (!warned) {
            warned = true;
            klog_warning("tcp: bad checksum, segment dropped\n");
        }
        return;
    }

    uint16_t src_port = be16(p + T_SRC_PORT);
    uint16_t dst_port = be16(p + T_DST_PORT);
    uint32_t seq      = be32(p + T_SEQ);
    uint32_t ack      = be32(p + T_ACK);
    uint8_t  off_flags = p[T_OFF_FLAGS];
    uint8_t  data_off = (uint8_t)((off_flags >> 4) * 4);
    uint8_t  flags    = p[T_OFF_FLAGS + 1];

    if (data_off < T_HDR_MIN || data_off > len) return;

    const uint8_t *payload = p + data_off;
    uint16_t       plen    = (uint16_t)(len - data_off);
    //log_write("tcp.h: dispatching src=%u, dst=%u, seq=%u, ack=%u, flags=%u\n",
    //         (unsigned)src_port,(unsigned)dst_port,
    //        (unsigned)seq,(unsigned)ack,
    //         (unsigned)flags);

    /* We only deal with NET_LOCAL_PORT:http; other ports are dropped */
    if (dst_port != NET_LOCAL_PORT) {
        /* If it's an attempted connection to another port, RST it. */
        //if (flags & TCP_SYN) {
        //    log_write("tcp.h: connection flags: %u\n", (unsigned)flags);
        //}
        log_write("tcp.h: dropping connection\n");
        return;
    }

    /* CLOSED: only a SYN can open the slot */
    if (g_conn.state == TCP_STATE_CLOSED) {
        if (!(flags & TCP_SYN) || (flags & TCP_ACK)) return;

        g_conn.client_ip   = src_ip;
        memcpy(g_conn.client_mac, src_mac, 6);
        g_conn.client_port = src_port;
        g_conn.local_port  = dst_port;
        g_conn.client_isn  = seq;
        g_conn.client_seq  = seq + 1;
        g_conn.our_isn     = 0x10000000u + (uint32_t)uptime_ms();
        g_conn.our_seq     = g_conn.our_isn;
        g_conn.rx_len      = 0;
        g_conn.state       = TCP_STATE_SYN_RCVD;
        tcp_send_segment(&g_conn, TCP_SYN | TCP_ACK, 0, 0);
        //log_write("tcp.h: sending %u bytes, rx_len = %u\n", (unsigned)plen, (unsigned)g_conn.rx_len);
        return;
    }

    /* Not closed: match the client. */
    if (g_conn.client_ip != src_ip || g_conn.client_port != src_port) {
        klog_warning("tcp.h: unexpected endpoint: src=%u, port=%u\n",
            (unsigned)g_conn.client_ip, (unsigned)g_conn.client_port);
        log_write("tcp.h: unexpected endpoint: src=%u, port=%u\n",
            (unsigned)g_conn.client_ip, (unsigned)g_conn.client_port);
        return;
    }

    /* TCP_STATE_SYN_RCVD: wait for the ACK of our SYN-ACK */
    if (g_conn.state == TCP_STATE_SYN_RCVD) {
        if (!(flags & TCP_ACK) || ack != g_conn.our_seq) return;
        g_conn.state = TCP_STATE_ESTABLISHED;
        g_conn.last_active_ms = uptime_ms();
        /* no return: this ACK may already carry the GET */
    }

    /* ESTABLISHED */
    if (g_conn.state == TCP_STATE_ESTABLISHED) {
        //if (flags & TCP_RST) { g_conn.state = TCP_STATE_CLOSED; return; }
        if (flags & TCP_RST) { tcp_reset_slot(&g_conn); return; }
        if (flags & TCP_FIN) {
            /* ACK the FIN, then close on our side. */
            g_conn.client_seq = seq + plen + 1;
            tcp_send_segment(&g_conn, TCP_ACK, 0, 0);
            tcp_close(&g_conn);
            //log_write("tcp.h: connection closed\n");
            return;
        }

        if (plen > 0) {
            if (seq != g_conn.client_seq) {
                /* Duplicate or out-of-order segment: ACK current expected seq. */
                tcp_send_segment(&g_conn, TCP_ACK, 0, 0);
                return;
            }
            if ((uint32_t)g_conn.rx_len + plen > TCP_RX_BUF_SIZE) {
                tcp_close(&g_conn);
                tcp_reset_slot(&g_conn);
                return;
            }
            memcpy(g_conn.rx_buf + g_conn.rx_len, payload, plen);
            g_conn.rx_len = (uint16_t)(g_conn.rx_len + plen);
            g_conn.client_seq = seq + plen;
            g_conn.last_active_ms = uptime_ms();
            tcp_send_segment(&g_conn, TCP_ACK, 0, 0);

            /* Complete request? Look for \r\n\r\n. */
            //if (g_conn.rx_len >= 4) {
                //log_write("tcp.h: peek rx_buf[0..3]=%02x %02x %02x %02x\n",
                //     g_conn.rx_buf[0], g_conn.rx_buf[1], g_conn.rx_buf[2], g_conn.rx_buf[3]);
                //}
            for (uint16_t i = 0; i + 3 < g_conn.rx_len; i++) {

                if (g_conn.rx_buf[i]   == '\r' && g_conn.rx_buf[i+1] == '\n' &&
                    g_conn.rx_buf[i+2] == '\r' && g_conn.rx_buf[i+3] == '\n') {
                    //log_write("tcp.h: offloading connection (rx_len=%u)\n", g_conn.rx_len);
                    http_handle_request(&g_conn);
                    return;
                }
            }
        }
        return;
    }
}
