#include <stddef.h>
#include <stdint.h>
#include <lib/random.h>
#include <lib/hash.h>
#include <core/version.h>
#include <core/arch/cpu.h>
#include <core/dev/keyboard.h>
#include <core/dev/timer.h>
#include <core/dev/rtc.h>
#include <core/dev/pci.h>
#include <core/dev/pcica.h>
#include <core/network/e1000e.h>
#include <core/network/net.h>
#include <core/network/ipv4.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/panic.h>
#include <core/shell.h>
#include <core/ext.h>
#include <core/cmd.h>
#include <core/services/logger.h>
#include <core/services/loop.h>
#include <core/services/machine.h>


/* Loop.h back-end */

static uint32_t run_drain(void *ctx, uint32_t budget) {
    (void)ctx; (void)budget;
    timer_drain();
    return 0;
}
static uint32_t run_input(void *ctx, uint32_t budget) {
    (void)ctx;
    uint32_t n = 0;
    char c = 0;
    while (n < budget && kbd_poll(&c) == KBD_CHAR) {
        shell_tick(c);
        n++;
    }
    return n;
}
static struct task g_tasks[] = {
    { .name = "DRAIN", .run = run_drain, .budget = 16,  .period = 10 },
    { .name = "INPUT", .run = run_input, .budget = 16,  .period = 25 },
};

/* helpers, local library preq's initializers */
static void print_machine_info(void) {
    const struct cpu_info *cpu_metadata;
    uint64_t cpu_tsc_hz_v;
    cpu_metadata = cpu_probe();
    cpu_tsc_hz_v = cpu_tsc_hz();
    log_write("kernel           : %s-%s [%s]\n", SYM_BOOTNAME, SYM_VERSION, SYM_VERSION_INFO);
    log_write("machine          : %s (%s)\n", cpu_metadata->vendor, cpu_metadata->brand);
    log_write("threads per core : %u\n", (unsigned)cpu_metadata->threads_per_core);
    log_write("virtualised      : %s\n", cpu_is_virtualised() ? "true" : "false");
    log_write("TSC              : %luHz (%s)\n", (unsigned long)cpu_tsc_hz_v, cpu_tsc_source_name());
}
static void print_config(void) {
    if (!SYM_SHOW_CONFIG) return;
    log_write("config.h\n");
    log_write(" PMM_PAGE_SIZE   : %u\n", (unsigned)PMM_PAGE_SIZE);
    log_write(" VMM_PAGE_SIZE   : %u\n", (unsigned)VMM_PAGE_SIZE);
    log_write(" HEAP_CHUNK_SIZE : %u\n", (unsigned)HEAP_CHUNK_SIZE);
    log_write(" HEAP_ALIGN      : %u\n", (unsigned)HEAP_ALIGN);
    log_write(" TIMER_HZ        : %u\n", (unsigned)TIMER_HZ);
    log_write(" PIT_FREQ        : %llu\n",(unsigned long)PIT_FREQ);
    log_write(" TIMER_DIVISOR   : %u\n", (unsigned)timer_divisor());
    log_write(" KBD_SPIN_LIMIT  : %u\n", (unsigned)KBD_SPIN_LIMIT);
    log_write(" KBD_RING_SIZE   : %u\n", (unsigned)KBD_RING_SIZE);
    log_write(" KBD_PUBLISH_MS  : %u\n", (unsigned)KBD_PUBLISH_MS);
    log_write(" SHELL_LINE_MAX  : %u\n", (unsigned)SHELL_LINE_MAX);
    log_write(" SHELL_ARG_MAX   : %u\n", (unsigned)SHELL_ARG_MAX);
    log_write(" TOK_MAX         : %u\n", (unsigned)TOK_MAX);
    log_write(" CMD_MAX_ARGS    : %u\n", (unsigned)CMD_MAX_ARGS);
    log_write(" CONSOLE_MAX     : %u\n", (unsigned)CONSOLE_MAX);
    log_write(" LOG_SIZE        : %u\n", (unsigned)LOG_SIZE);
    log_write(" VFS_PATH_MAX    : %u\n", (unsigned)VFS_PATH_MAX);
    log_write(" VFS_NAME_MAX    : %u\n", (unsigned)VFS_NAME_MAX);
    log_write(" LOOP_MAX_TASKS  : %u\n", (unsigned)LOOP_MAX_TASKS);
}

static bool load_net_init(void) {
    log_write("net.h: net_init()\n");
    if (net_init()) {        /* try network stack next */
        bool net_arp_t = net_selftest();
        bool net_icmp_t = net_selftest_ipv4();
        if (net_arp_t && net_icmp_t) {
            log_write("net.h: selftest success\n");
            return true;
        } else {
            log_write("net.h: selftest failed\n");
            return false;
        }
    }
    log_write("net.h: network not available\n");
    klog_warning("net.h: network not available\n");
    return false;
}

static void load_lib_init(void) {
    rnd_init(RND_SEED);
    log_write("random.h (non-cryptographic, pseudo)\n");
    log_write(" ring            : %u bytes\n", (unsigned)RND_RING_SIZE);
    log_write(" seed            : %u\n", (unsigned)RND_SEED);
    uint16_t r_val16 = rnd_next();
    log_write(" warm-up         : %u, 16bits\n", (unsigned)r_val16);
    hash_init();            // hash.h init
    log_write("hash.h (non-cryptographic, pseudo)\n");
    log_write(" ring            : %u bytes\n", (unsigned)HASH_RING_SIZE);
    uint64_t r_val64 = hash_next();
    log_write(" warm-up         : %llu, 64bits\n", (unsigned long long)r_val64);
}

/* interface */

bool machine_can_run(void) {
    for (size_t i = 0; i < sizeof g_tasks / sizeof g_tasks[0]; i++)
        if (!loop_add(&g_tasks[i])) return false;
    return true;
}
bool machine_welcome(void) {
    if (!SYM_SHOW_BOOTLOG) { kprintf("\x1b[2J\x1b[H"); /* clean up */ }
    kprintf("Welcome, type 'help' for commands.\n");
    return true;
}
__attribute__((noreturn))
void machine_shutoff(void) {
    kprintf("Bye!\n");
    cpu_halt_forever();
}

void machine_bootstrap(void) {
    // need keyboard
    if (!kbd_init()) {
        klog_error("no PS/2 keyboard detected, halting...\n");
        cpu_halt_forever();     // no keyboard, halt.
    }
    /* open log file */
    log_open("/kernel.log");
    print_machine_info();
    print_config();
    /* pci discovery probe */
    log_write("pci.h: pci_discover()\n");
    if (pci_discover()) {
        pci_catalog_build();        /* analyze devices */
        pci_catalog_report();       /* inspection */
        load_net_init();            /* try load network */
    }
    load_lib_init();            // random.h, hash.h, klist.h (before extension init!)
    ext_init_all();             // extension dispatcher
    cmd_selfcheck();            // command table, self-test
    klog_info("Loading complete, ext=%zu, commands=%zu\n", ext_count(), cmd_count());
    shell_init();               // init shell loop
}
