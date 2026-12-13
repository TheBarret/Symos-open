#include <lib/json.h>
#include <lib/mem.h>
#include <lib/string.h>

static void put(struct json *j, const char *s, size_t n) {
    if (j->overflow) {
        return;
    }
    if (n >= j->cap - j->len) { /* keep one byte for the NUL */
        j->overflow = true;
        return;
    }
    memcpy(j->buf + j->len, s, n);
    j->len += n;
    j->buf[j->len] = '\0';
}

static void put_quoted(struct json *j, const char *s, size_t n) {
    static const char hex[] = "0123456789abcdef";

    put(j, "\"", 1);
    for (size_t i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '"' || ch == '\\') {
            char esc[2] = { '\\', (char)ch };
            put(j, esc, sizeof(esc));
        } else if (ch < 0x20) {
            char esc[6] = { '\\', 'u', '0', '0', hex[ch >> 4], hex[ch & 0xf] };
            put(j, esc, sizeof(esc));
        } else {
            put(j, s + i, 1);
        }
    }
    put(j, "\"", 1);
}

/* Separator and optional "key": that precede every value. */
static void prefix(struct json *j, const char *key) {
    if (j->comma) {
        put(j, ",", 1);
    }
    if (key) {
        put_quoted(j, key, strlen(key));
        put(j, ":", 1);
    }
    j->comma = true;
}

static void open_scope(struct json *j, const char *key, const char *bracket) {
    prefix(j, key);
    put(j, bracket, 1);
    j->comma = false;
}

static void close_scope(struct json *j, const char *bracket) {
    put(j, bracket, 1);
    j->comma = true;
}

void json_init(struct json *j, char *buf, size_t cap) {
    j->buf = buf;
    j->cap = cap;
    j->len = 0;
    j->comma = false;
    j->overflow = (!buf || cap == 0);
    if (!j->overflow) {
        buf[0] = '\0';
    }
}

bool json_ok(const struct json *j) { return !j->overflow; }
void json_object_begin(struct json *j, const char *key) { open_scope(j, key, "{"); }
void json_object_end(struct json *j)                    { close_scope(j, "}"); }
void json_array_begin(struct json *j, const char *key)  { open_scope(j, key, "["); }
void json_array_end(struct json *j)                     { close_scope(j, "]"); }

void json_strn(struct json *j, const char *key, const char *val, size_t n) {
    prefix(j, key);
    if (val) {
        put_quoted(j, val, n);
    } else {
        put(j, "null", 4);
    }
}

void json_str(struct json *j, const char *key, const char *val) {
    json_strn(j, key, val, val ? strlen(val) : 0);
}

void json_u64(struct json *j, const char *key, uint64_t val) {
    char tmp[20]; /* UINT64_MAX has 20 digits */
    size_t i = sizeof(tmp);
    do {
        tmp[--i] = (char)('0' + val % 10);
        val /= 10;
    } while (val);

    prefix(j, key);
    put(j, tmp + i, sizeof(tmp) - i);
}

void json_bool(struct json *j, const char *key, bool val) {
    prefix(j, key);
    put(j, val ? "true" : "false", val ? 4 : 5);
}
