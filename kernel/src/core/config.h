#ifndef CORE_CONFIG_H
#define CORE_CONFIG_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* codebase: 0.3.0 */
/* incorrect settings can result in unpredictable behaviors!  */

#define SYM_USE_TCON        true   /* TUI console (fbcon extension) */
#define SYM_USE_HTTP        true   /* http (dashboard: http://localhost:8080) */
#define SYM_SHOW_BOOTLOG    true   /* verbosity, echo bootlog */
#define SYM_SHOW_CONFIG     false  /* verbosity, echo config.h  */

/* Serial settings
 * Ref: src/core/arch/serial.h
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

/* Network settings
 * Ref: src/core/network/net.h, src/core/network/e1000e.h, tcp.c
 *
 * NET_IP4(a,b,c,d) packs an IPv4 address in the host-order / big-endian-style
 * form used throughout the stack (NET_OUR_IP 10.0.2.15, NET_GATEWAY_IP 10.0.2.2).
 *
 * NET_LOCAL_PORT is the only TCP listen port (HTTP).
 * NET_TCP_MSS is the per-segment payload cap in tcp_send_chunked (conservative).
 * NET_FLUSH_BUDGET caps RX frames drained per net_flush tick.
 * NET_SELFTEST_RETRIES / NET_SELFTEST_SLEEP_MS bound ARP and ICMP selftests.
 */
#define NET_IP4(a,b,c,d) ((((uint32_t)(a) & 0xFFu) << 24) | (((uint32_t)(b) & 0xFFu) << 16) | (((uint32_t)(c) & 0xFFu) <<  8) |  ((uint32_t)(d) & 0xFFu))
#define NET_OUR_IP          NET_IP4(10, 0, 2, 15)   /* 10.0.2.15 */
#define NET_GATEWAY_IP      NET_IP4(10, 0, 2, 2)    /* 10.0.2.2  */
#define NET_MTU             1500u
#define NET_FRAME_MAX       2048u
#define NET_LOCAL_PORT      80u
#define NET_TCP_MSS         1400u
#define NET_FLUSH_BUDGET    8
#define NET_SELFTEST_RETRIES  200
#define NET_SELFTEST_SLEEP_MS 10

/* ARP cache: small, fixed, no heap. TTL in milliseconds. */
#define ARP_CACHE_SIZE      16
#define ARP_ENTRY_TTL_MS    60000u

/* e1000e driver tunables. Ring sizes are descriptors, buffers are bytes.
 * TX needs only enough ring to cover a burst; RX wants more so a slow drain
 * doesn't drop frames. 64 is the datasheet minimum for both; 16/16 works
 * on QEMU but is below spec. Bump to 64/64 if you ever see ring underruns. */
#define E1000_TX_RING_DESC  16u
#define E1000_RX_RING_DESC  16u
#define E1000_TX_BUF_SIZE   2048u
#define E1000_RX_BUF_SIZE   2048u

/* MMIO window in kernel VA. 2 MiB is enough for one NIC BAR0 (128 KiB)
 * plus headroom for future devices. Must not collide with the kernel
 * image (0xFFFFFFFF80000000) or HHDM (0xFFFF800000000000). */
#define MMIO_WINDOW_BASE    0xFFFFA00000000000ull
#define MMIO_WINDOW_SIZE    (2ull * 1024 * 1024)

/* HTTP settings
 * ref: /core/network/http.h
 *
 * HTTP_R_BODY must hold the /status JSON. Worst-case sketch with a long
 * SYM_VERSION_INFO (64): fixed keys/punctuation ~180 + names ~80
 * + 8×20-digit counters + 1×10-digit tasks ≈ 430 bytes. 2048 is the
 * documented floor (#50/#51) with headroom for growth.
 */
#define HTTP_R_BODY     2048u    /* /status (and small error) body buffer */
#define HTTP_R_MAX      16384u   /* full response: headers + body */


/* Fail at build */
_Static_assert((PMM_PAGE_SIZE  & (PMM_PAGE_SIZE  - 1)) == 0, "config.h: PMM_PAGE_SIZE must be a power of two");
_Static_assert((VMM_PAGE_SIZE  & (VMM_PAGE_SIZE  - 1)) == 0, "config.h: VMM_PAGE_SIZE must be a power of two");
_Static_assert((HEAP_ALIGN     & (HEAP_ALIGN     - 1)) == 0, "config.h: HEAP_ALIGN must be a power of two");
_Static_assert(HEAP_ALIGN >= 8,                              "config.h: HEAP_ALIGN below 8 wastes header space");
_Static_assert(HEAP_MIN_BLOCK_SIZE == HEAP_ALIGN,            "config.h: HEAP_MIN_BLOCK_SIZE must equal HEAP_ALIGN");
_Static_assert(PMM_PAGE_SIZE == VMM_PAGE_SIZE,               "config.h: PMM and VMM must agree on page size");
_Static_assert(TIMER_MAX_TASKS > 0,                          "config.h: TIMER_MAX_TASKS must be positive");
_Static_assert(NET_MTU <= NET_FRAME_MAX - 14,                "config.h: NET_MTU must fit in an Ethernet frame");
_Static_assert(NET_IP4(10, 0, 2, 15) == 0x0A00020Fu,         "config.h: NET_IP4 packing mismatch");
_Static_assert(E1000_TX_BUF_SIZE >= NET_MTU + 14,            "config.h: TX buf must hold an MTU frame");
_Static_assert(E1000_RX_BUF_SIZE >= NET_FRAME_MAX,           "config.h: RX buf must hold NET_FRAME_MAX");
_Static_assert(ARP_CACHE_SIZE > 0,                           "config.h: ARP_CACHE_SIZE must be positive");
_Static_assert(NET_TCP_MSS > 0 && NET_TCP_MSS <= NET_MTU - 40,"config.h: NET_TCP_MSS out of range");
_Static_assert((MMIO_WINDOW_SIZE & (VMM_PAGE_SIZE - 1)) == 0,"config.h: MMIO_WINDOW_SIZE must be page-aligned");
_Static_assert((MMIO_WINDOW_BASE  & (VMM_PAGE_SIZE - 1)) == 0,"config.h: MMIO_WINDOW_BASE must be page-aligned");
_Static_assert(HTTP_R_BODY >= 2048,                          "config.h: HTTP_R_BODY too small for /status");
_Static_assert(HTTP_R_MAX >= HTTP_R_BODY + 512,              "config.h: HTTP_R_MAX needs room for headers");

#endif
