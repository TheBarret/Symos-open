#ifndef CORE_CONFIG_H
#define CORE_CONFIG_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* codebase: 0.3.0 */

/* incorrect settings can result in unpredictable behaviors!  */

/* TUI console toggle (fbcon extension) */
#define SYM_USE_TCON true

/* bootlog toggle */
#define SYM_SHOW_BOOTLOG true

/* Serial settings
 * Ref: src/core/serial.h
 */
#define COM1 0x3F8
#define SERIAL_TX_HOLD 100000   // spin-up

/* PMM settings
 * Ref: src/core/pmm.h
 */
#define PMM_PAGE_SIZE 4096

/* VMM settings
 * Ref: src/core/vmm.h
 */
#define VMM_PAGE_SIZE 4096

/* HEAP settings
 * Ref: src/core/heap.h
 */
#define HEAP_CHUNK_SIZE     (256 * 1024)    /* 262144 */
#define HEAP_ALIGN          16
#define HEAP_MIN_BLOCK_SIZE HEAP_ALIGN

/* PIC settings
 * Ref: src/core/pic.h
 */
#define PIC_VECTOR_BASE 0x20

/* Timer settings
 * Ref: src/core/timer.h
 * Ref: src/core/timer.h
 *
 * TIMER_HZ is the requested rate; the PIT divisor is an integer,
 * so the actual rate is PIT_FREQ / (PIT_FREQ / TIMER_HZ),
 * which is close to but not exactly TIMER_HZ. Query timer_hz() for the real value.
 */
#define TIMER_HZ  1000u
#define PIT_FREQ  1193182ull        /* Hz, the PIT's input clock */
#define PIT_CH0   0x40
#define PIT_CMD   0x43
#define TIMER_MAX_TASKS 16u


/* Keyboard settings
 * Ref: src/core/dev/keyboard.c
 */
#define KBD_SPIN_LIMIT 5000 /* 5000 - 10k cycles */
#define KBD_RING_SIZE 256u
#define KBD_PUBLISH_MS 250u /* 100 - 250 ticks */

/* Shell settings
 * Ref: src/core/shell.h
 */
#define SHELL_LINE_MAX  128u
#define SHELL_ARG_MAX   (CMD_MAX_ARGS + 1)

/* Console settings
 * Ref: src/core/console.h
 */
#define CONSOLE_MAX 4
#define LOG_SIZE    16384   /* 16kb, log kept in RAM for late-attaching consoles */

/* VFS settings
 * Ref: src/core/vfs.h
 */
#define VFS_PATH_MAX 128
#define VFS_NAME_MAX 32

/* Klog settings
 * Ref: src/core/klog.h
 */
#define SYM_TSC_ENABLED     false  // column ticks (TSC enabled)
#define SYM_TAG_EMPTY       " "    // column char (TSC disbaled, fallback)

/* kernel message types */
#define SYM_TAG             "\x1b[0;95m[ KERN ]\x1b[0m"     // Bright Magenta
#define SYM_TAG_EXT         "\x1b[0;94m[ EXT  ]\x1b[0m"     // Bright Blue
#define SYM_TAG_INFO        "\x1b[0;37m[ INFO ]\x1b[0m"     // Standard White
#define SYM_TAG_WARNING     "\x1b[1;33;7m[ WARN ]\x1b[0m"   // Amber/Yellow inverted, bold
#define SYM_TAG_ERROR       "\x1b[1;91;7m[ ERR  ]\x1b[0m"   // Bright Red inverted, bold

/* fbcon settings
 * Ref: src/ext/fbcon/fbcon.h
 */
#define SYM_FBCON_BG UINT32_C(0x000a0a0a)
#define SYM_FBCON_FG UINT32_C(0x0033ff66)

/* Command dispatcher settings
 * Ref: src/core/cmd.h
 */
#define TOK_MAX 24u      /* longest single parameter, e.g. "[iterations:num]" */
#define CMD_MAX_ARGS 16      /* most arguments one command can take */

/* Extensions settings
 * Ref: src/core/ext.h
 * Extension load priority table
 */
enum ext_prio {
    EXT_PRIO_ALWAYS_FIRST   = 0,   // Always first in-line
    EXT_PRIO_CONSOLE        = 10,  // Output backends
    EXT_PRIO_DRIVER         = 10,  // Hardware drivers
    EXT_PRIO_FS             = 20,  // Filesystem
    EXT_PRIO_SERVICE        = 30,  // Shell applications
    EXT_PRIO_APPLET         = 40,  // Extension applications
};


/* Thread manager settings
 * Ref: src/core/services/loop.h
 */
#define LOOP_MAX_TASKS 16u

/* Rnd settings
 * Ref: src/lib/random.h
 */
#define RND_RING_SIZE   32u         /* ring bytes */
#define RND_SEED        0xAB38u      /* xorshift non-zero base seed */
#define RND_SEED_ALT    0x25EFu      /* xorshift non-zero base seed fallback */

/* Hash settings
 * Ref: src/lib/hash.h
 */
#define HASH_RING_SIZE      128u         /* ring bytes */
#define HASH_SEED_FALLBACK  0x9E3779B97F4A7C15ull
#define HASH_FOLD           0x100000001B3ull

/* Fail at build */
_Static_assert((PMM_PAGE_SIZE  & (PMM_PAGE_SIZE  - 1)) == 0, "config.h: PMM_PAGE_SIZE must be a power of two");
_Static_assert((VMM_PAGE_SIZE  & (VMM_PAGE_SIZE  - 1)) == 0, "config.h: VMM_PAGE_SIZE must be a power of two");
_Static_assert((HEAP_ALIGN     & (HEAP_ALIGN     - 1)) == 0, "config.h: HEAP_ALIGN must be a power of two");
_Static_assert(HEAP_ALIGN >= 8,                              "config.h: HEAP_ALIGN below 8 wastes header space");
_Static_assert(HEAP_MIN_BLOCK_SIZE == HEAP_ALIGN,            "config.h: HEAP_MIN_BLOCK_SIZE must equal HEAP_ALIGN");
_Static_assert(PMM_PAGE_SIZE == VMM_PAGE_SIZE,               "config.h: PMM and VMM must agree on page size");
_Static_assert(TIMER_MAX_TASKS > 0,                          "config.h: TIMER_MAX_TASKS must be positive");
#endif
