#ifndef CORE_NETWORK_STATUS_H
#define CORE_NETWORK_STATUS_H

#include <stdbool.h>
#include <lib/json.h>

/* Writes the members of one section. Called on every request, so values are live. */
typedef void (*status_fn)(struct json *j);

/* Adds "name": { ... } to /status. `name` is not copied, so use a literal.
 * Returns false on bad arguments, a duplicate name or a full table. */
bool status_register(const char *name, status_fn fn);

/* Writes the whole status document. Returns false if it did not fit. */
bool status_render(struct json *j);

#endif
