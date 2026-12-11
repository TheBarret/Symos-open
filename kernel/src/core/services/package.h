#ifndef CORE_SERVICES_PACKAGE_H
#define CORE_SERVICES_PACKAGE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

struct pk_module {
    const char *path;      /* module_path as written in limine.conf  */
    //const char *cmdline;   /* module_cmdline (NULL if absent)        */
    const void *data;      /* kernel VA, Limine-owned, read-only     */
    uint64_t    size;      /* bytes                                  */
};

/* Returns number of loaded modules (0 if Limine gave us none). */
int pk_count(void);

/* Returns NULL if index out of range. */
const struct pk_module *pk_get(int index);

/* Find by exact path match. Returns NULL if not found. */
const struct pk_module *pk_find(const char *path);

#endif
