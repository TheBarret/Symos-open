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
#include <core/version.h>
#include <core/dev/console.h>
#include <core/network/tcp.h>
#include <core/network/net.h>
#include <core/network/http.h>
#include <core/network/status.h>
#include <core/services/machine.h>
#include <core/services/package.h>
#include <core/services/logger.h>


/* codebase: 0.3.0 */

static uint64_t      g_http_served = 0;
static uint64_t      g_http_dropped = 0;
static uint64_t      g_http_notfound = 0;
static uint64_t      g_http_badreq = 0;
static uint64_t      g_http_error = 0;

static char g_body[HTTP_R_BODY];
static char g_resp[HTTP_R_MAX];

struct http_request {
    enum method method;
    const char *path;       /* points into rx_buf, not NUL terminated */
    size_t      path_len;
};

struct route {
    const char *path;
    enum method method;
    int  (*handler)(struct tcp_conn *client, const struct route *route);
    const char *file;       /* module to serve (serve_file only) */
    void (*after)(void);    /* runs once a 200 is sent and the connection closed */
    bool quiet;             /* don't log successful hits */
};

/* responses */

static const char *reason_for(int code) {
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    default:  return "Internal Server Error";
    }
}

static bool send_response(struct tcp_conn *client, int code, const char *type, const char *body, size_t body_len) {
    int hdr_len = ksnprintf(g_resp, sizeof(g_resp),
        "HTTP/1.0 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "\r\n",
        code, reason_for(code), type, body_len);

    if (hdr_len <= 0 || (size_t)hdr_len >= sizeof(g_resp)) {
        log_write("http.c: header formatting failed or truncated (%d)\n", hdr_len);
        g_http_error++;
        return false;
    }
    size_t head = (size_t)hdr_len;
    if (body_len > sizeof(g_resp) - head) {
        log_write("http.c: response too large (%zu + %zu)\n", head, body_len);
        g_http_error++;
        return false;
    }
    memcpy(g_resp + head, body, body_len);
    return tcp_send_chunked(client, g_resp, (uint16_t)(head + body_len));
}

/* returns code, so handlers can `return reply(...)` */
static int reply(struct tcp_conn *client, int code, const char *type, const char *body, size_t body_len) {
    if (code == 200) { g_http_served++; }
    if (!send_response(client, code, type, body, body_len)) {
        log_write("http.c: send_response() failed, dropping...\n");
    }
    return code;
}

static int reply_json(struct tcp_conn *client, int code, const char *body) {
    if (code == 200) { g_http_served++; }
    if (code == 404) { g_http_notfound++; }
    if (code == 405) { g_http_badreq++; }
    if (code == 500) { g_http_badreq++; }
    return reply(client, code, "application/json", body, strlen(body));
}

/* handlers */

static const char *content_type_for(const char *path) {
    static const struct { const char *ext, *type; } types[] = {
        { ".html", "text/html; charset=utf-8" },
        { ".htm",  "text/html; charset=utf-8" },
        { ".css",  "text/css" },
        { ".js",   "application/javascript" },
        { ".json", "application/json" },
        { ".ico",  "image/x-icon" },
        { ".png",  "image/png" },
        { ".svg",  "image/svg+xml" },
    };
    size_t len = strlen(path);

    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        size_t n = strlen(types[i].ext);
        if (len > n && memcmp(path + len - n, types[i].ext, n) == 0) {
            return types[i].type;
        }
    }
    return "application/octet-stream";
}

static int serve_file(struct tcp_conn *client, const struct route *route) {
    const struct pk_module *m = pk_find(route->file);
    if (m == NULL || m->data == NULL || m->size == 0) {
        return reply_json(client, 404, "{\"error\":\"not found\"}");
    }
    return reply(client, 200, content_type_for(route->file),
                 (const char *)m->data, (size_t)m->size);
}

static int serve_status(struct tcp_conn *client, const struct route *route) {
    (void)route;
    struct json j;
    json_init(&j, g_body, sizeof(g_body));

    if (!status_render(&j)) {
        log_write("http.c: /status JSON did not fit in %zu bytes\n", sizeof(g_body));
        return reply_json(client, 500, "{\"error\":\"json buffer overflow\"}");
    }
    return reply(client, 200, "application/json", j.buf, j.len);
}

static int serve_console(struct tcp_conn *client, const struct route *route) {
    (void)route;
    static char buf[HTTP_R_MAX - HTTP_HDR_RESERVE];
    size_t n = console_snapshot(buf, sizeof(buf));
    return reply(client, 200, "text/plain; charset=utf-8", buf, n);
}

static int serve_ok(struct tcp_conn *client, const struct route *route) {
    (void)route;
    return reply_json(client, 200, "{\"ok\":true}");
}


/* routing */

static const struct route routes[] = {
    { .path = "/",                 .method = REQ_METHOD_GET,  .handler = serve_file, .file = HTTP_DASHBOARD },
    { .path = "/favicon.ico",      .method = REQ_METHOD_GET,  .handler = serve_file, .file = "/boot/favicon.ico" },
    { .path = "/status",           .method = REQ_METHOD_GET,  .handler = serve_status, .quiet = true },
    { .path = "/console",          .method = REQ_METHOD_GET,  .handler = serve_console },
    { .path = "/machine/shutdown", .method = REQ_METHOD_POST, .handler = serve_ok, .after = machine_shutoff }, /* machine.h */
    /* TODO bus: std_output, std_input, std_timer, std_clock, std_storage, std_aux */
    { .path = "/machine/bus",      .method = REQ_METHOD_POST, .handler = serve_ok },    /* experimental */
};

static const struct route *find_route(const char *path, size_t len) {
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        if (strlen(routes[i].path) == len && memcmp(routes[i].path, path, len) == 0) {
            return &routes[i];
        }
    }
    return NULL;
}

/* request parsing */

static bool parse_request_line(const uint8_t *buf, size_t len, struct http_request *req) {
    if (!buf) return false;

    size_t end = 0;
    while (end < len && buf[end] != '\r' && buf[end] != '\n') end++;

    size_t start;
    if (end > 4 && memcmp(buf, "GET ", 4) == 0) {
        req->method = REQ_METHOD_GET;
        start = 4;
    } else if (end > 5 && memcmp(buf, "POST ", 5) == 0) {
        req->method = REQ_METHOD_POST;
        start = 5;
    } else {
        return false;
    }

    for (size_t i = start; i < end; i++) {
        if (buf[i] == ' ') {
            req->path = (const char *)buf + start;
            req->path_len = i - start;
            return req->path_len > 0;
        }
    }
    return false;
}

void http_handle_request(struct tcp_conn *client) {
    if (!client) return;

    struct http_request req;
    if (!parse_request_line(client->rx_buf, client->rx_len, &req)) {
        reply_json(client, 400, "{\"error\":\"bad request\"}");
        log_write("http.c: 400 Bad Request\n");
        tcp_close(client);
        return;
    }

    const struct route *route = find_route(req.path, req.path_len);
    int code;

    if (!route) {
        code = reply_json(client, 404, "{\"error\":\"not found\"}");
    } else if (route->method != req.method) {
        code = reply_json(client, 405, "{\"error\":\"method not allowed\"}");
    } else {
        code = route->handler(client, route);
    }

    if (code != 200 || !route->quiet) {
        log_write("http.c: %d %s %.*s\n", code,
                  req.method == REQ_METHOD_GET ? "GET" : "POST",
                  (int)req.path_len, req.path);
    }

    tcp_close(client);      /* the only close; client is not touched after this */

    if (code == 200 && route->after) route->after();
}

/* diagnostics */

uint64_t http_get_served(void) { return g_http_served; }
uint64_t http_get_dropped(void) { return g_http_dropped; }
uint64_t http_get_notfound(void) { return g_http_notfound; }
uint64_t http_get_badreq(void) { return g_http_badreq; }
uint64_t http_get_error(void) { return g_http_error; }
