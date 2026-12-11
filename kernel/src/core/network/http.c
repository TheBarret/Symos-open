#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <core/version.h>
#include <core/kprintf.h>
#include <core/dev/timer.h>
#include <core/arch/pmm.h>
#include <core/arch/heap.h>
#include <core/services/loop.h>
#include <core/network/tcp.h>
#include <core/network/net.h>
#include <core/klog.h>
#include <core/services/logger.h>

/* codebase: 0.3.0 */

static const char DASHBOARD_HTML[] =
    #include <ext/assets/dashboard.2.inc> /* dashboard templates */
;

static const char HTTP_404_BODY[] = "{\"error\":\"not found\"}";
static const char HTTP_405_BODY[] = "{\"error\":\"method not allowed\"}";
static const char HTTP_400_BODY[] = "{\"error\":\"bad request\"}";
static const char HTTP_500_OVERFLOW[] = "{\"error\":\"json buffer overflow\"}";

static char g_body[HTTP_R_BODY];
static char g_resp[HTTP_R_MAX];

bool send_formatted_response(struct tcp_conn *c,
                                    int status_code,
                                    const char *status_text,
                                    const char *content_type,
                                    const char *body,
                                    size_t body_len) {
    if (!c || !status_text || !content_type) {
        return false;
    }
    if (body_len > 0 && !body) {
        return false;
    }
    int hdr_len = ksnprintf(g_resp, sizeof(g_resp),
        "HTTP/1.0 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "\r\n",
        status_code, status_text, content_type, body_len);

    if (hdr_len <= 0 || (size_t)hdr_len >= sizeof(g_resp)) {
        log_write("http.c: header formatting failed or truncated (%d)\n", hdr_len);
        return false;
    }

    size_t header_bytes = (size_t)hdr_len;
    if (body_len > sizeof(g_resp) - header_bytes) {
        log_write("http.c: response too large (%zu + %zu > %zu)\n",
                  header_bytes, body_len, sizeof(g_resp));
        return false;
    }

    if (body_len > 0) {
        memcpy(g_resp + header_bytes, body, body_len);
    }

    size_t total_len = header_bytes + body_len;
    if (total_len > UINT16_MAX) {
        log_write("http.c: response exceeds uint16_t tcp_send_bytes limit (%zu)\n", total_len);
        return false;
    }

    return tcp_send_chunked(c, g_resp, (uint16_t)total_len);
}

bool parse_request_line(const uint8_t *buf, uint16_t len,
                               bool *is_get,
                               const char **path, uint16_t *path_len) {
    *is_get = false;
    *path = NULL;
    *path_len = 0;

    if (!buf || len == 0) {
        return false;
    }

    /* Find end of first line (\r\n or \n) */
    uint16_t line_end = len;
    for (uint16_t i = 0; i < len; i++) {
        if (buf[i] == '\r' || buf[i] == '\n') {
            line_end = i;
            break;
        }
    }

    /* Check for GET method */
    if (line_end >= sizeof("GET ") - 1 + 1 &&
        memcmp(buf, "GET ", sizeof("GET ") - 1) == 0) {
        *is_get = true;
        const char *p = (const char *)buf + (sizeof("GET ") - 1);
        uint16_t rem = (uint16_t)(line_end - (sizeof("GET ") - 1));
        for (uint16_t i = 0; i < rem; i++) {
            if (p[i] == ' ') {
                *path = p;
                *path_len = i;
                return (*path_len > 0);
            }
        }
        return false;
    }

    /* Check if another HTTP verb was used (e.g., POST, HEAD, PUT) */
    for (uint16_t i = 0; i < line_end; i++) {
        if (buf[i] == ' ') {
            return true; /* Valid verb format, but not GET -> 405 */
        }
    }

    return false;
}

void handle_status(struct tcp_conn *c) {
    struct heap_stats h = heap_get_stats();
    struct pmm_stats  p = pmm_get_stats();
    struct loop_stats l = loop_get_stats();

    int body_len = ksnprintf(g_body, sizeof(g_body),
        "{\"kernel\":\"%s\",\"version\":\"%s-%s\","
        "\"uptime_ms\":%llu,"
        "\"heap\":{\"used\":%zu,\"free\":%zu,\"chunks\":%zu,\"blocks\":%zu},"
        "\"pmm\":{\"total\":%zu,\"free\":%zu},"
        "\"loop\":{\"passes\":%llu,\"halts\":%llu,\"tasks\":%u}}",
        SYM_BOOTNAME, SYM_VERSION, SYM_VERSION_INFO,
        (unsigned long long)uptime_ms(),
        h.bytes_used, h.bytes_free, h.chunks, h.blocks,
        p.total_frames, p.free_frames,
        (unsigned long long)l.passes, (unsigned long long)l.halts,
        (unsigned)l.tasks);

    if (body_len <= 0 || (size_t)body_len >= sizeof(g_body)) {
        log_write("http.c: /status JSON truncated or failed (%d)\n", body_len);
        if (!send_formatted_response(c, 500, "Internal Server Error",
                                     "application/json",
                                     HTTP_500_OVERFLOW, sizeof(HTTP_500_OVERFLOW) - 1)) {
            klog_warning("http: send_formatted_response failed\n");
        }
        return;
    }

    if (!send_formatted_response(c, 200, "OK", "application/json",
                                 g_body, (size_t)body_len)) {
        klog_warning("http: send_formatted_response failed\n");
    }
}

void http_handle_request(struct tcp_conn *c) {
    if (!c) {
        return;
    }

    //log_write("http.c: request received, rx_len=%u\n", (unsigned)c->rx_len);
    bool is_get = false;
    const char *path = NULL;
    uint16_t path_len = 0;

    if (!parse_request_line(c->rx_buf, c->rx_len, &is_get, &path, &path_len)) {
        if (!send_formatted_response(c, 400, "Bad Request", "application/json",
                                     HTTP_400_BODY, sizeof(HTTP_400_BODY) - 1)) {
            klog_warning("http: send_formatted_response failed\n");
        }
        tcp_close(c);
        return;
    }

    if (!is_get) {
        if (!send_formatted_response(c, 405, "Method Not Allowed", "application/json",
                                     HTTP_405_BODY, sizeof(HTTP_405_BODY) - 1)) {
            klog_warning("http: send_formatted_response failed\n");
        }
        tcp_close(c);
        return;
    }

    if (path_len == 1 && path[0] == '/') {
        if (!send_formatted_response(c, 200, "OK",
                                     "text/html; charset=utf-8",
                                     DASHBOARD_HTML,
                                     sizeof(DASHBOARD_HTML) - 1)) {
            klog_warning("http: send_formatted_response failed\n");
        }
    } else if (path_len == sizeof("/status") - 1 &&
               memcmp(path, "/status", sizeof("/status") - 1) == 0) {
        handle_status(c);
    } else {
        if (!send_formatted_response(c, 404, "Not Found", "application/json",
                                     HTTP_404_BODY, sizeof(HTTP_404_BODY) - 1)) {
            klog_warning("http: send_formatted_response failed\n");
        }
    }

    log_write("http.c: GET %.*s\n", (int)path_len, path);
    tcp_close(c);
}
