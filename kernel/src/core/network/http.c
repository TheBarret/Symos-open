#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <lib/seed.h>
#include <lib/random.h>
#include <lib/json.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/bus.h>
#include <core/dev/console.h>
#include <core/network/tcp.h>
#include <core/network/net.h>
#include <core/network/http.h>
#include <core/network/status.h>
#include <core/services/machine.h>
#include <core/services/package.h>
#include <core/services/logger.h>


/* codebase: 0.3.0 */


static char g_body[HTTP_R_BODY];
static char g_resp[HTTP_R_MAX];

/* responses */

static bool send_response(struct tcp_conn *client, int code, const char *reason,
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
    return tcp_send_chunked(client, g_resp, (uint16_t)(head + body_len));
}

static void reply(struct tcp_conn *client, int code, const char *reason,
                  const char *type, const char *body, size_t body_len) {
    if (!send_response(client, code, reason, type, body, body_len)) {
        log_write("http: send_response() failed, dropping...\n");
    }
}

static void reply_json(struct tcp_conn *client, int code, const char *reason,
                       const char *body) {
    reply(client, code, reason, "application/json", body, strlen(body));
}

/* handlers */

static const char *content_type_for(const char *path, size_t len) {
    if (len > 5 && memcmp(path + len - 5, ".html", 5) == 0) return "text/html; charset=utf-8";
    if (len > 4 && memcmp(path + len - 4, ".css",  4) == 0) return "text/css";
    if (len > 3 && memcmp(path + len - 3, ".js",   3) == 0) return "application/javascript";
    if (len > 4 && memcmp(path + len - 4, ".json", 4) == 0) return "application/json";
    if (len > 4 && memcmp(path + len - 4, ".ico",  4) == 0) return "image/x-icon";
    if (len > 4 && memcmp(path + len - 4, ".png",  4) == 0) return "image/png";
    if (len > 4 && memcmp(path + len - 4, ".svg",  4) == 0) return "image/svg+xml";
    return "application/octet-stream";
}

static void handle_dashboard(struct tcp_conn *client, const char *path, size_t len) {
    (void)path;
    (void)len;
    const struct pk_module *m = pk_find(HTTP_DASHBOARD);
    if (m == NULL || m->data == NULL || m->size == 0) {
        reply_json(client, 404, "Not Found", "{\"error\":\"not found\"}");
        return;
    }
    reply(client, 200, "OK", "text/html; charset=utf-8",
          (const char *)m->data, (size_t)m->size);
}

static void handle_static(struct tcp_conn *client, const char *path, size_t len) {
    char kpath[128];
    int n = ksnprintf(kpath, sizeof(kpath), "/boot%.*s", (int)len, path);
    if (n <= 0 || (size_t)n >= sizeof(kpath)) {
        reply_json(client, 404, "Not Found", "{\"error\":\"not found\"}");
        return;
    }
    const struct pk_module *m = pk_find(kpath);
    if (!m) {
        reply_json(client, 404, "Not Found", "{\"error\":\"not found\"}");
        return;
    }
    reply(client, 200, "OK", content_type_for(path, len),
          (const char *)m->data, (size_t)m->size);
}

static void handle_status(struct tcp_conn *client, const char *path, size_t len) {
    (void)path;
    (void)len;
    struct json j;
    json_init(&j, g_body, sizeof(g_body));

    if (!status_render(&j)) {
        log_write("http.c: /status JSON did not fit in %zu bytes\n", sizeof(g_body));
        reply_json(client, 500, "Internal Server Error", "{\"error\":\"json buffer overflow\"}");
        return;
    }
    reply(client, 200, "OK", "application/json", j.buf, j.len);
}

static void handle_console(struct tcp_conn *client, const char *path, size_t len) {
    (void)path; (void)len;
    static char buf[HTTP_R_MAX - 1];
    size_t n = console_snapshot(buf, sizeof(buf));
    reply(client, 200, "OK", "text/plain; charset=utf-8", buf, n);
}

static void handle_bus(struct tcp_conn *client, const char *path, size_t len) {
    (void)path; (void)len;
    // todo
    // std_output(void);
    // std_input(void);
    // std_timer(void);
    // std_clock(void);
    // std_storage(void);
    // std_aux(void);

    reply_json(client, 200, "OK", "{\"ok\":true}");
    tcp_close(client);
}

static void handle_resetrng(struct tcp_conn *client, const char *path, size_t len) {
    (void)path; (void)len;
    reply_json(client, 200, "OK", "{\"ok\":true}");
    tcp_close(client);
    seed_refresh(SEED_Q_HW);
    rnd16_reset();
    rnd32_reset();
    rnd16_next();
    rnd32_next();
}

static void handle_shutdown(struct tcp_conn *client, const char *path, size_t len) {
    (void)path; (void)len;
    reply_json(client, 200, "OK", "{\"ok\":true}");
    tcp_close(client);
    machine_shutoff();
}

/* request routes */
static const struct {
    const char *path;
    enum method method;
    void (*handler)(struct tcp_conn *client, const char *path, size_t len);
} routes[] = {
    { "/",                 REQ_METHOD_GET,  handle_dashboard },
    { "/favicon.ico",      REQ_METHOD_GET,  handle_static    },
    { "/status",           REQ_METHOD_GET,  handle_status    },
    { "/console",          REQ_METHOD_GET,  handle_console   },
    { "/machine/resetrng", REQ_METHOD_POST, handle_resetrng  },
    { "/machine/shutdown", REQ_METHOD_POST, handle_shutdown  },
    { "/machine/bus",      REQ_METHOD_POST, handle_bus       },
};

/* validate requested path */
static void dispatch(struct tcp_conn *client, enum method m, const char *path, size_t len) {
    for (size_t i = 0; i < sizeof(routes)/sizeof(routes[0]); i++) {
        if (strlen(routes[i].path) != len ||
            memcmp(routes[i].path, path, len) != 0) continue;
        if (routes[i].method != m) {
            reply_json(client, 405, "Method Not Allowed",
                       "{\"error\":\"method not allowed\"}");
            return;
        }
        routes[i].handler(client, path, len);
        return;
    }
    reply_json(client, 404, "Not Found", "{\"error\":\"not found\"}");
}

/* request parsing */

static enum method parse_request_line(const uint8_t *buf, size_t len,
                                      const char **path, size_t *path_len) {
    if (!buf) return REQ_METHOD_UNKNOWN;
    size_t end = 0;
    while (end < len && buf[end] != '\r' && buf[end] != '\n') end++;
    if (end < 4) return REQ_METHOD_UNKNOWN;

    enum method m;
    size_t verb_len;
    if (memcmp(buf, "GET ", 4) == 0)       { m = REQ_METHOD_GET;  verb_len = 4; }
    else if (memcmp(buf, "POST ", 5) == 0) { m = REQ_METHOD_POST; verb_len = 5; }
    else return REQ_METHOD_UNKNOWN;

    for (size_t i = verb_len; i < end; i++) {
        if (buf[i] == ' ') {
            *path = (const char *)buf + verb_len;
            *path_len = i - verb_len;
            return *path_len > 0 ? m : REQ_METHOD_UNKNOWN;
        }
    }
    return REQ_METHOD_UNKNOWN;
}

void http_handle_request(struct tcp_conn *client) {
    if (!client) { return; }

    const char *path = NULL;
    size_t path_len = 0;

    enum method req_m = parse_request_line(client->rx_buf, client->rx_len, &path, &path_len);

    switch (req_m) {
    case REQ_METHOD_GET:
    case REQ_METHOD_POST:
        /* dispatch decides 405 vs 404 vs run */
        dispatch(client, req_m, path, path_len);
        log_write("http.c: 200 %s %.*s\n",req_m == REQ_METHOD_GET ? "GET" : "POST", (int)path_len, path);
        break;
    case REQ_METHOD_UNKNOWN:
        reply_json(client, 400, "Bad Request", "{\"error\":\"bad request\"}");
        log_write("http.c: 400 Bad Request %.*s\n", (int)path_len, path);
        break;
    }

    tcp_close(client);
}
