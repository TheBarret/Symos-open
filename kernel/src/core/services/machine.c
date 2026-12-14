#include <stddef.h>
#include <stdint.h>
#include <lib/seed.h>
#include <lib/random.h>

#include <core/version.h>
#include <core/arch/cpu.h>
#include <core/dev/keyboard.h>
#include <core/dev/console.h>
#include <core/dev/timer.h>
#include <core/dev/vfs.h>
#include <core/dev/rtc.h>
#include <core/dev/pci.h>
#include <core/dev/pcica.h>
#include <core/network/net.h>
#include <core/network/ipv4.h>
#include <core/network/e1000e.h>

#include <core/kprintf.h>
#include <core/klog.h>
#include <core/panic.h>
#include <core/shell.h>
#include <core/ext.h>
#include <core/cmd.h>
#include <core/bus.h>
#include <core/services/mmio.h>
#include <core/services/logger.h>
#include <core/services/loop.h>
#include <core/services/machine.h>

/* machine.h is a bootstrapping and final approach loader for the kernel */

/* codebase: 0.3.0 */


/* ********************************************************************** */
/* Primary tasks: timer.h, keyboard.h and shell.h are essential sub-systems,
 * these should always go first, and have a period budget of around 10 ~ 20ms.
 */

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
    { .name = "timers", .run = run_drain, .budget = 16,  .period = 20 },
    { .name = "kbdpoll", .run = run_input, .budget = 16,  .period = 30 },
};
/* ********************************************************************** */
/* Gathers cpu info and logs them to logger.h */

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

/* ********************************************************************** */
/* bus.h hot-wires all `/dev` subsystems to an unified standard convention:
 * - output     : *std_output(void);  (console driver, with multiple sinks)
 * - input      : *std_input(void);   (keyboard driver)
 * - timer      : *std_timer(void);   (pit driver, programmable interrupts)
 * - clock      : *std_clock(void);   (cmos, RTC driver)
 * - storage    : *std_storage(void); (ramfs driver)
 * - auxiliary  : *std_aux(void);     (entropy driver)
 *
 */

static const struct port_output output_ops = {
    .name = "screen",
    .write = console_write,
};

static const struct port_input input_ops = {
    .name    = "keyboard",
    .poll    = kbd_poll,
    .getchar = kbd_getchar,
    .wait    = kbd_wait,
};

static const struct port_timer timer_ops = {
    .name      = "pit",
    .hz        = timer_hz,
    .ticks     = timer_ticks,
    .uptime_ms = uptime_ms,
    .sleep_ms  = timer_sleep_ms,
    .after     = timer_after,
    .cancel    = timer_cancel,
};

static const struct port_clock rtc_ops = {
    .name         = "cmos",
    .gettime      = rtc_gettime,
    .settime      = rtc_settime,
    .get_unixtime = rtc_get_unixtime,
    .set_unixtime = rtc_set_unixtime,
};

static const struct port_storage vfs_ops = {
    .name    = "ramfs",
    .open    = vfs_open,
    .close   = vfs_close,
    .read    = vfs_read,
    .write   = vfs_write,
    .lseek   = vfs_lseek,
    .mkdir   = vfs_mkdir,
    .unlink  = vfs_unlink,
    .stat    = vfs_stat,
    .readdir = vfs_readdir,
};

static const struct port_auxiliary aux_ops = {
    .name   = "random",
    .next16 = rnd16_next,
    .next32 = rnd32_next,
    .bytes  = rnd64_fill,
};

static bool load_bus_classes(void) {
    /* console */
    struct bus_device devoutput = {
        .name    = "output",
        .class   = BUS_CLASS_OUTPUT,
        .version = BUS_ABI_VERSION,
        .tag     = seed_pop(SEED_TAG_RND64),
        .ops     = &output_ops,
    };
    if (bus_register(&devoutput) != 0) { return false; }
    /* keyboard */
    struct bus_device devinput = {
        .name    = "input",
        .class   = BUS_CLASS_INPUT,
        .version = BUS_ABI_VERSION,
        .tag     = seed_pop(SEED_TAG_RND64),
        .ops     = &input_ops,
    };
    if (bus_register(&devinput) != 0) { return false; }
    /* timer */
    struct bus_device devpit = {
        .name    = "pit",
        .class   = BUS_CLASS_TIMER,
        .version = BUS_ABI_VERSION,
        .tag     = seed_pop(SEED_TAG_RND64),
        .ops     = &timer_ops,
    };
    if (bus_register(&devpit) != 0) { return false; }
    /* clock */
    struct bus_device devcmos = {
        .name    = "cmos",
        .class   = BUS_CLASS_CLOCK,
        .version = BUS_ABI_VERSION,
        .tag     = seed_pop(SEED_TAG_RND64),
        .ops     = &rtc_ops,
    };
    if (bus_register(&devcmos) != 0) { return false; }
    /* storage */
    struct bus_device devramfs = {
        .name    = "ramfs",
        .class   = BUS_CLASS_STORAGE,
        .version = BUS_ABI_VERSION,
        .tag     = seed_pop(SEED_TAG_RND64),
        .ops     = &vfs_ops,
    };
    if (bus_register(&devramfs) != 0) { return false; }
    /* aux */
    struct bus_device devaux = {
        .name    = "random",
        .class   = BUS_CLASS_AUXILIARY,
        .version = BUS_ABI_VERSION,
        .tag     = seed_pop(SEED_TAG_RND64),
        .ops     = &aux_ops,
    };
    if (bus_register(&devaux) != 0) { return false; }
    return true;
}

static bool load_bus(void) {
    bus_init();
    if (!load_bus_classes()) { klog_error("load_bus_classes() failed\n"); }
    seed_refresh(SEED_Q_HW); /* refresh seed provider */
    return true;
}
/* ********************************************************************** */
/* network layers */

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

/* ********************************************************************** */
/* discrete library, feature initializers */

static void load_lib_init(void) {
    if (CPU_USE_SSE) { cpu_feature_enable(CPU_F_SSE); }     /* enable SSE */
    seed_init();    /* 64bit seed pool */
    rnd16_reset();  /* 16bit prng provider */
    rnd32_reset();  /* 32bit prng provider */
    rnd16_next();   /* warm up */
    rnd32_next();   /* warm up */
}

/* ********************************************************************** */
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
    /* pci discovery probe */
    if (SYM_USE_PCI) {
        if (pci_discover()) {
            pci_catalog_build();        /* analyze devices */
            pci_catalog_report();               /* inspection */
            if (SYM_USE_NET) load_net_init(); /* load network */
        }
        mmio_dump();
    }
    load_lib_init();            // seed.h, random.h initializers
    load_bus();                 /* bus init */
    ext_init_all();             // extension dispatcher
    cmd_selfcheck();            // command table, self-test

    klog_info("Loading complete, ext=%zu, commands=%zu\n", ext_count(), cmd_count());
    shell_init();               // init shell loop
}
