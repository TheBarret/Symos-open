#ifndef CORE_NETWORK_TCP_H
#define CORE_NETWORK_TCP_H

#include <stdbool.h>
#include <stdint.h>

/* codebase: 0.3.0 */

#define TCP_RX_BUF_SIZE   2048
#define TCP_TX_BUF_SIZE   2048

/* One connection at a time. Fits the Arduino model: no state table,
 * no concurrency, no retransmit. If the client retries, we re-handshake. */
struct tcp_conn {
    uint8_t  state;             /* TCP_STATE_* below */
    uint32_t client_ip;         /* host-order-as-written-big-endian */
    uint8_t  client_mac[6];
    uint16_t client_port;
    uint16_t local_port;        /* 80 */

    uint32_t our_isn;
    uint32_t our_seq;           /* next seq we will send */
    uint32_t client_isn;
    uint32_t client_seq;        /* next seq we expect from client */

    uint8_t  rx_buf[TCP_RX_BUF_SIZE];
    uint16_t rx_len;
};

enum tcp_state {
    TCP_STATE_CLOSED = 0,
    TCP_STATE_SYN_RCVD,
    TCP_STATE_ESTABLISHED,
};

/* Handle one TCP segment. `p` points at the TCP header, `len` is the
 * segment length. src_ip is the sender (host-order-as-written). */
void tcp_handle(const uint8_t *p, uint16_t len,
                uint32_t src_ip, const uint8_t *src_mac);

/* Called by the HTTP layer (inside tcp_handle) when a complete request
 * has been received. The handler must call tcp_send_bytes() one or more
 * times, then tcp_close(). */
void http_handle_request(struct tcp_conn *c);

/* Send `len` bytes on the current connection. Blocks until TX completes
 * (polling). Updates our_seq. */
bool tcp_send_bytes(struct tcp_conn *c, const void *data, uint16_t len);
bool tcp_send_chunked(struct tcp_conn *c, const char *data, uint16_t len);

/* Send FIN and transition to CLOSED. */
bool tcp_close(struct tcp_conn *c);

/* Diagnostics. */
const struct tcp_conn *tcp_current(void);

#endif
