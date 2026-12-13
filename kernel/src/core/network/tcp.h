#ifndef CORE_NETWORK_TCP_H
#define CORE_NETWORK_TCP_H

#include <stdbool.h>
#include <stdint.h>
#include <core/version.h>

/* codebase: 0.3.0 */

/* One connection at a time. */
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

    uint64_t last_active_ms;
    uint64_t synack_sent_ms;
    uint8_t  synack_retries;

    uint8_t  rx_buf[TCP_RX_BUF_SIZE];
    uint16_t rx_len;
};

enum tcp_state {
    TCP_STATE_CLOSED = 0,
    TCP_STATE_SYN_RCVD,
    TCP_STATE_ESTABLISHED,
};

void tcp_handle(const uint8_t *p, uint16_t len,
                uint32_t src_ip, const uint8_t *src_mac);
void tcp_poll(void);

void http_handle_request(struct tcp_conn *c);

bool tcp_send_bytes(struct tcp_conn *c, const void *data, uint16_t len);
bool tcp_send_chunked(struct tcp_conn *c, const char *data, uint16_t len);
bool tcp_close(struct tcp_conn *c);
const struct tcp_conn *tcp_current(void);

#endif
