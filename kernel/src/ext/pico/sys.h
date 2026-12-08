#ifndef EXT_PICO_SYS_H
#define EXT_PICO_SYS_H

#include <stdint.h>
#include <core/dev/timer.h>
#include <ext/pico/pico.h>
#include <ext/pico/globals.h>
#include <ext/fbcon/fbcon.h>


/* args = R0..R3 at call time. Write the result to *ret (goes to R0).
 * Return CPU_E_OK or an error code. */
typedef int (*cpu_sys_fn)(Machine *m, const uint16_t args[4], uint16_t *ret);

/* Kernel side: bind a function to a service id. Returns 0 if id is taken. */
int cpu_sys_register(uint8_t id, cpu_sys_fn fn);

/* Machine side: called by machine_step for opcode 0xF. Returns 1 = keep running. */
int cpu_sys_call(Machine *m, uint8_t id);

/* For handlers: is [addr, addr+len) inside pico memory? */
int cpu_mem_span_ok(uint16_t addr, uint16_t len);


/* Wiring file (sys_kernel.c): the only place pico touches kernel code */
void cpu_sys_register_kernel(void);

/* extensions */

int system_write(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_sleep(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_fg_set(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_bg_set(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_fg_reset(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_bg_reset(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_flush(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_autoflush(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_clear(Machine *m, const uint16_t a[4], uint16_t *ret);
int system_fb_refresh(Machine *m, const uint16_t a[4], uint16_t *ret);

#endif
