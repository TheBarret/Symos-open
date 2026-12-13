#ifndef CORE_NETWORK_HTTP_H
#define CORE_NETWORK_HTTP_H

/* codebase: 0.3.0 */

struct tcp_conn;

/* Parses the request in c->rx_buf, replies and closes the connection. */
void http_handle_request(struct tcp_conn *c);

#endif
