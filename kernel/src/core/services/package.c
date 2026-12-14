#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <limine.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <core/version.h>
#include <core/services/package.h>
#include <core/services/logger.h>


__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request mod_req = {
    .id = LIMINE_MODULE_REQUEST_ID,
    .revision = 0,
};

int pk_count(void) {
    if (!mod_req.response) return 0;
    return (int)mod_req.response->module_count;
}

const struct pk_module *pk_get(int index) {
    log_write("package.h: pk_get(index=%i)\n", (signed)index);
    static struct pk_module out;
    if (!mod_req.response) return NULL;
    if (index < 0 || (uint64_t)index >= mod_req.response->module_count) return NULL;
    const struct limine_file *f = mod_req.response->modules[index];
    out.path    = f->path;
    out.data    = f->address;
    out.size    = f->size;
    return &out;
}

const struct pk_module *pk_find(const char *path) {
    int n = pk_count();
    log_write("package.h: pk_find(module=%s)\n", path);
    for (int i = 0; i < n; i++) {
        const struct pk_module *m = pk_get(i);
        if (m && m->path && strcmp(m->path, path) == 0) return m;
    }
    log_write("package.h: could not find module %s\n", path);
    return NULL;
}
