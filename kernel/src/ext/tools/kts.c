#include <stddef.h>
#include <stdint.h>
#include <core/cmd.h>
#include <core/ext.h>
#include <core/klog.h>
#include <core/kprintf.h>
#include <core/services/loop.h>

int cmd_loop_info_fn(const struct cmd_args *a) {
    (void)a;
    loop_display_status();
    return CMD_OK;
}
