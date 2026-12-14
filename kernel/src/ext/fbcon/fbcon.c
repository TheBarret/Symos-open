#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <core/version.h>
#include <core/arch/boot.h>
#include <core/arch/heap.h>
#include <core/dev/console.h>
#include <core/dev/timer.h>
#include <core/kprintf.h>
#include <core/klog.h>
#include <core/ext.h>
#include <core/cmd.h>
#include <flanterm.h>
#include <flanterm_backends/fb.h>
#include <ext/assets/fonts.h>
#include <ext/fbcon/fbcon.h>
#include <ext/fbcon/tui.h>
#include <core/services/loop.h>
#include <core/services/logger.h>

/* codebase: 0.3.0 */

static struct flanterm_context *term;
static struct limine_framebuffer *fb;

struct flanterm_context *fbcon_get_term(void) { return term; }
struct limine_framebuffer *fbcon_get_fb(void)  { return fb;  }

static uint32_t theme_bg = SYM_FBCON_BG; // ref: config.h
static uint32_t theme_fg = SYM_FBCON_FG; // ref: config.h

uint32_t fbcon_theme_bg(void) { return theme_bg; }
uint32_t fbcon_theme_fg(void) { return theme_fg; }

/* mute ability */

static bool fbcon_muted;
void fbcon_set_muted(bool state) { fbcon_muted = state; }

/*  geometry  */

uint32_t fbcon_cols(void) {
    if (term == NULL) return 0;
    size_t c = 0, r = 0;
    flanterm_get_dimensions(term, &c, &r);
    return (uint32_t)c;
}

uint32_t fbcon_rows(void) {
    if (term == NULL) return 0;
    size_t c = 0, r = 0;
    flanterm_get_dimensions(term, &c, &r);
    return (uint32_t)r;
}

/*  cursor */

void fbcon_cursor_get(uint32_t *x, uint32_t *y) {
    if (term == NULL) return;
    size_t cx = 0, cy = 0;
    flanterm_get_cursor_pos(term, &cx, &cy);
    if (x) *x = (uint32_t)cx;
    if (y) *y = (uint32_t)cy;
}

void fbcon_cursor_set(uint32_t x, uint32_t y) {
    if (term == NULL) return;
    flanterm_set_cursor_pos(term, (size_t)x, (size_t)y);
}

/*  active colour (stream state)  */

void fbcon_fg_set(uint8_t colour, bool bright) {
    if (term == NULL) return;
    flanterm_set_text_fg(term, (size_t)colour, bright);
}
void fbcon_fg_reset(void) {
    if (term == NULL) return;
    flanterm_reset_text_fg(term);
}
void fbcon_bg_set(uint8_t colour, bool bright) {
    if (term == NULL) return;
    flanterm_set_text_bg(term, (size_t)colour, bright);
}
void fbcon_bg_reset(void) {
    if (term == NULL) return;
    flanterm_reset_text_bg(term);
}

/*  flush / batching - */

void fbcon_flush(void) {
    if (term == NULL) return;
    flanterm_flush(term);
}

void fbcon_full_refresh(void) {
    if (term == NULL) return;
    flanterm_full_refresh(term);
}

void fbcon_autoflush(bool on) {
    if (term == NULL) return;
    flanterm_set_autoflush(term, on);
}

/*  clear  */

void fbcon_clear(void) {
    if (term == NULL) return;
    flanterm_clear(term, true);
}

/*  theme  */

void fbcon_theme_set(uint32_t bg, uint32_t fg) {
    theme_bg = bg;
    theme_fg = fg;
    /* Flanterm reads theme_bg/theme_fg by pointer on next draw.
     * A palette change needs every cell re-rendered, so full_refresh. */
    fbcon_full_refresh();
}

/*  stream sink  */
static void fbcon_write(const char *buf, size_t len) {
    if (fbcon_muted) return;
    size_t start = 0;
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == '\n') {
            flanterm_write(term, buf + start, i - start);
            flanterm_write(term, "\r\n", 2);
            start = i + 1;
        }
    }
    flanterm_write(term, buf + start, len - start);
}
/* front-end */
static const struct port_output fbcon_sink = { "flanterm", fbcon_write };

/* init */
static int fbcon_allocate(void) {
    fb = boot_framebuffer();
    if (fb == NULL) return 1;
    if (fb->memory_model != LIMINE_FRAMEBUFFER_RGB || fb->bpp != 32) return 2;

    term = flanterm_fb_init(
        kmalloc, NULL,
        fb->address, fb->width, fb->height, fb->pitch,
        fb->red_mask_size, fb->red_mask_shift,
        fb->green_mask_size, fb->green_mask_shift,
        fb->blue_mask_size, fb->blue_mask_shift,
        NULL,
        NULL, NULL,
        &theme_bg, &theme_fg,
        NULL, NULL,
        (void *)cp850_8x16_font, CP850_8X16_WIDTH, CP850_8X16_HEIGHT,
        1, 0, 0, 0,
        FLANTERM_FB_ROTATE_0,
        true);
    if (term == NULL) return 3;

    klog_info("Viewport: width=%u, height=%u, bg=%u, fg=%u\n",
             (unsigned)fb->width, (unsigned)fb->height, (unsigned)theme_bg, (unsigned)theme_fg);
    log_write("    fbcon_init(width=%u,height=%u,bg=%u,fg=%u)\n",
             (unsigned)fb->width, (unsigned)fb->height, (unsigned)theme_bg, (unsigned)theme_fg);

    if (console_register(&fbcon_sink) != CONSOLE_OK) {
        klog_error("console_register() failed, fbcon_sink is not subscribed!\n");
        return 1;
    }
    return 0;
}

/*
static int cmd_tconsole_fn(const struct cmd_args *a) {
        (void)a;
        tui_init();
        return CMD_OK;
}
 */
//SYM_COMMAND(tcon, "", "TUI Console", cmd_tconsole_fn);

/* extension greeter */
static int fbcon_init(void) {
    if (fbcon_allocate() == 0) {
        if (SYM_USE_TCON) tui_init();
        return 0;
    }
    return 1;
}
SYM_EXTENSION(flanterm_mintsuki_c99, fbcon_init, EXT_PRIO_CONSOLE);
