#ifndef CORE_NETWORK_HTTP_H
#define CORE_NETWORK_HTTP_H

/* codebase: 0.3.0 */

struct tcp_conn;

enum request_kind {
    REQ_GET,
    REQ_NOT_GET,
    REQ_BAD
};
enum method {
    REQ_METHOD_GET,
    REQ_METHOD_POST,
    REQ_METHOD_UNKNOWN
};

/* Parses the request in c->rx_buf, replies and closes the connection. */
void http_handle_request(struct tcp_conn *client);

#endif
