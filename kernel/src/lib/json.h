#ifndef LIB_JSON_H
#define LIB_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Minimal JSON writer over a fixed buffer, commas and escaping are automatic.
 * Overflow is sticky: write everything, then check json_ok() once.
 * Pass key = NULL for the root value and for array elements. */
struct json {
    char  *buf;
    size_t cap;
    size_t len;
    bool   comma;
    bool   overflow;
};

void json_init(struct json *j, char *buf, size_t cap);
bool json_ok(const struct json *j);

void json_object_begin(struct json *j, const char *key);
void json_object_end(struct json *j);
void json_array_begin(struct json *j, const char *key);
void json_array_end(struct json *j);

void json_str(struct json *j, const char *key, const char *val);
void json_strn(struct json *j, const char *key, const char *val, size_t n);
void json_u64(struct json *j, const char *key, uint64_t val);
void json_bool(struct json *j, const char *key, bool val);

#endif
