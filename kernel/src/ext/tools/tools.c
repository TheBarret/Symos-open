#include <stdbool.h>
#include <stdint.h>
#include <core/version.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/cmd.h>
#include <core/ext.h>
#include <ext/tools/memtest.h>
#include <ext/tools/vheap.h>
#include <ext/tools/kts.h>

// codebase: 0.3.0

/* memtest.h */
SYM_COMMAND(memtest, "", "Perform Memory test", cmd_memtest_fn);

/* loop.h */
SYM_COMMAND(kts, "", "Display kernel thread status", cmd_loop_info_fn);

/* vheap.h */
SYM_COMMAND(vheap, "", "Display heap status", cmd_heapmap_fn);

/* extension greeter */
static int tools_ext_init(void) { return 0; }
SYM_EXTENSION(extra, tools_ext_init, EXT_PRIO_APPLET);
