#include <stdbool.h>
#include <stdint.h>
#include <lib/measure.h>
#include <core/version.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/cmd.h>
#include <core/ext.h>
#include <core/services/package.h>

int cmd_pkg_list(const struct cmd_args *a) {
    (void)a;
    int n = pk_count();
    if (n == 0) { kprintf("pk.h: no iso modules found\n"); return 0; }
    kprintf("  ┐ MODULE                                                ┐ SIZE\n");
    kprintf("  └───────────────────────────────────────────────────────┼────────\n");
    for (int i = 0; i < n; i++) {
        const struct pk_module *m = pk_get(i);
        char tmp_runs[32];
        bytes_format_i64(tmp_runs, sizeof(tmp_runs), (unsigned long long)m->size, NULL);
        kprintf("    %-52s %8s\n",
                m->path ? m->path : "(null)", tmp_runs);
    }
    kprintf("  └────────────────────────────────────────────────────────────────\n");
    return 0;
}

/* Todo
static int cmd_pkg_unpack(const struct cmd_args *a) {

}
 */
