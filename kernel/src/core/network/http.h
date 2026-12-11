#ifndef CORE_NETWORK_HTTP_H
#define CORE_NETWORK_HTTP_H

#include <stdbool.h>
#include <stdint.h>

/* codebase: 0.3.0 */

bool send_formatted_response(struct tcp_conn *c,
                                    int status_code,
                                    const char *status_text,
                                    const char *content_type,
                                    const char *body,
                                    size_t body_len);

bool parse_request_line(const uint8_t *buf, uint16_t len,
                               bool *is_get,
                               const char **path, uint16_t *path_len);

void handle_status(struct tcp_conn *c);
void http_handle_request(struct tcp_conn *c);

#endif
