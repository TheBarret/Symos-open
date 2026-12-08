#include <core/klog.h>
#include <core/kprintf.h>
#include <ext/pico/globals.h>
#include <ext/pico/sys.h>

static cpu_sys_fn g_sys[CPU_SYS_FN_MAX];

int cpu_sys_register(uint8_t id, cpu_sys_fn fn) {
    if (fn == NULL || g_sys[id] != NULL) return 0;   /* no silent override */
    g_sys[id] = fn;
    return 1;
}

int cpu_mem_span_ok(uint16_t addr, uint16_t len) {
    /* uint16_t addresses can't leave the array, but addr + len can */
    return (uint32_t)addr + len <= CPU_MEMORY_SIZE;
}

int cpu_sys_call(Machine *m, uint8_t id) {
    if (m == NULL) return 0;

    uint16_t args[4];
    for (uint8_t i = 0; i < 4; i++) args[i] = cpu_get_register(m, i);

    uint16_t ret = 0;
    int err = g_sys[id] ? g_sys[id](m, args, &ret) : CPU_E_NOSYS;

    uint16_t r0 = err ? (uint16_t)err : ret;
    cpu_set_register(m, 0, r0);

    /* C = error, Z = (R0 == 0), V = 0 */
    m->bus.flags.carry    = err      ? BIT_ONE : BIT_ZERO;
    m->bus.flags.zero     = (r0 == 0) ? BIT_ONE : BIT_ZERO;
    m->bus.flags.overflow = BIT_ZERO;
    return 1;
}

/* SYS functions */

int system_write(Machine *m, const uint16_t a[4], uint16_t *ret) {
    uint16_t ptr = a[0], len = a[1];
    if (!cpu_mem_span_ok(ptr, len)) return CPU_E_FAULT;

    char buffer[CPU_SYS_WRITE_MAX+1];
    uint16_t done = 0;
    while (done < len) {
        uint16_t n = (uint16_t)((len - done > CPU_SYS_WRITE_MAX) ? CPU_SYS_WRITE_MAX : (len - done));
        for (uint16_t i = 0; i < n; i++) {
            buffer[i] = (char)(cpu_read(m, (uint16_t)(ptr + done + i)) & 0xFF);
        }
        buffer[n] = '\0';
        kprintf("%s", buffer);
        done = (uint16_t)(done + n);
    }
    *ret = len;
    return CPU_E_OK;
}

int system_sleep(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m;
    (void)ret;
    uint16_t ms = a[0];
    if (!cpu_mem_span_ok(0, ms)) return CPU_E_FAULT;
    timer_sleep_ms(ms);
    return CPU_E_OK;
}

int system_fb_fg_set(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)ret;
    const uint8_t v = (uint8_t)(a[0] & 0x0F);
    fbcon_fg_set(v & 0x07, (v & 0x08) != 0);
    return CPU_E_OK;
}

int system_fb_bg_set(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)ret;
    const uint8_t v = (uint8_t)(a[0] & 0x0F);
    fbcon_bg_set(v & 0x07, (v & 0x08) != 0);
    return CPU_E_OK;
}

int system_fb_fg_reset(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)a; (void)ret;
    fbcon_fg_reset();
    return CPU_E_OK;
}
int system_fb_bg_reset(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)a; (void)ret;
    fbcon_bg_reset();
    return CPU_E_OK;
}

int system_fb_flush(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)a; (void)ret;
    fbcon_flush();
    return CPU_E_OK;
}
int system_fb_autoflush(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)ret;
    fbcon_autoflush(a[0] != 0);
    return CPU_E_OK;
}

int system_fb_clear(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)a; (void)ret;
    fbcon_clear();
    return CPU_E_OK;
}
int system_fb_refresh(Machine *m, const uint16_t a[4], uint16_t *ret) {
    (void)m; (void)a; (void)ret;
    fbcon_full_refresh();
    return CPU_E_OK;
}
