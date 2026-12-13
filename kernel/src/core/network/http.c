#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <lib/json.h>
#include <core/kprintf.h>
#include <core/network/tcp.h>
#include <core/network/net.h>
#include <core/network/http.h>
#include <core/network/status.h>
#include <core/klog.h>
#include <core/services/logger.h>

/* codebase: 0.3.0 */

static const char DASHBOARD_HTML[] =
    #include <ext/assets/dashboard.2.inc> /* dashboard templates */
;

static char g_body[HTTP_R_BODY];
static char g_resp[HTTP_R_MAX];

enum request_kind { REQ_GET, REQ_NOT_GET, REQ_BAD };

/* responses */

static bool send_response(struct tcp_conn *c, int code, const char *reason,
                          const char *type, const char *body, size_t body_len) {
    int hdr_len = ksnprintf(g_resp, sizeof(g_resp),
        "HTTP/1.0 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "\r\n",
        code, reason, type, body_len);

    if (hdr_len <= 0 || (size_t)hdr_len >= sizeof(g_resp)) {
        log_write("http.c: header formatting failed or truncated (%d)\n", hdr_len);
        return false;
    }

    size_t head = (size_t)hdr_len;
    if (body_len > sizeof(g_resp) - head || head + body_len > UINT16_MAX) {
        log_write("http.c: response too large (%zu + %zu)\n", head, body_len);
        return false;
    }

    memcpy(g_resp + head, body, body_len);
    return tcp_send_chunked(c, g_resp, (uint16_t)(head + body_len));
}

static void reply(struct tcp_conn *c, int code, const char *reason,
                  const char *type, const char *body, size_t body_len) {
    if (!send_response(c, code, reason, type, body, body_len)) {
        klog_warning("http: send_response failed\n");
    }
}

static void reply_json(struct tcp_conn *c, int code, const char *reason,
                       const char *body) {
    reply(c, code, reason, "application/json", body, strlen(body));
}

/* handlers */

static void handle_dashboard(struct tcp_conn *c) {
    reply(c, 200, "OK", "text/html; charset=utf-8", DASHBOARD_HTML, sizeof(DASHBOARD_HTML) - 1);
}

static void handle_status(struct tcp_conn *c) {
    struct json j;
    json_init(&j, g_body, sizeof(g_body));

    if (!status_render(&j)) {
        log_write("http.c: /status JSON did not fit in %zu bytes\n", sizeof(g_body));
        reply_json(c, 500, "Internal Server Error", "{\"error\":\"json buffer overflow\"}");
        return;
    }
    reply(c, 200, "OK", "application/json", j.buf, j.len);
}

static const struct {
    const char *path;
    void (*handler)(struct tcp_conn *c);
} routes[] = {
    { "/",       handle_dashboard },
    { "/status", handle_status    },
};

static void dispatch(struct tcp_conn *c, const char *path, size_t len) {
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        if (strlen(routes[i].path) == len && memcmp(routes[i].path, path, len) == 0) {
            routes[i].handler(c);
            return;
        }
    }
    reply_json(c, 404, "Not Found", "{\"error\":\"not found\"}");
}

/* request parsing */

static enum request_kind parse_request_line(const uint8_t *buf, size_t len,
                                            const char **path, size_t *path_len) {
    if (!buf) {
        return REQ_BAD;
    }

    size_t end = 0;
    while (end < len && buf[end] != '\r' && buf[end] != '\n') {
        end++;
    }

    if (end >= 4 && memcmp(buf, "GET ", 4) == 0) {
        for (size_t i = 4; i < end; i++) {
            if (buf[i] == ' ') {
                *path = (const char *)buf + 4;
                *path_len = i - 4;
                return *path_len > 0 ? REQ_GET : REQ_BAD;
            }
        }
        return REQ_BAD;
    }

    /* Some other verb -> 405; no space at all -> garbage */
    for (size_t i = 0; i < end; i++) {
        if (buf[i] == ' ') {
            return REQ_NOT_GET;
        }
    }
    return REQ_BAD;
}

void http_handle_request(struct tcp_conn *c) {
    if (!c) {
        return;
    }

    const char *path = NULL;
    size_t path_len = 0;

    switch (parse_request_line(c->rx_buf, c->rx_len, &path, &path_len)) {
    case REQ_GET:
        dispatch(c, path, path_len);
        log_write("http.c: GET %.*s\n", (int)path_len, path);
        break;
    case REQ_NOT_GET:
        reply_json(c, 405, "Method Not Allowed", "{\"error\":\"method not allowed\"}");
        break;
    case REQ_BAD:
        reply_json(c, 400, "Bad Request", "{\"error\":\"bad request\"}");
        break;
    }

    tcp_close(c);
}
