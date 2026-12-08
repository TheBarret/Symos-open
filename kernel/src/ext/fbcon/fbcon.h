#ifndef EXT_FBCON_FBCON_H
#define EXT_FBCON_FBCON_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <flanterm.h>

/* codebase: 0.3.0 */
struct limine_framebuffer;
/* Live objects owned by fbcon.c after successful init.
 * NULL before init; never freed (fbcon is a boot-time extension). */
struct flanterm_context *fbcon_get_term(void);
struct limine_framebuffer *fbcon_get_fb(void);
/*  geometry  */
/* Grid dimensions in cells. 0 before successful init. */
uint32_t fbcon_cols(void);
uint32_t fbcon_rows(void);
/*  cursor */
/* Zero-based cell coordinates. get leaves values untouched if x or y is NULL. get/set are no-ops before init. */
void fbcon_cursor_get(uint32_t *x, uint32_t *y);
void fbcon_cursor_set(uint32_t x, uint32_t y);
/*  active colour (stream state)  */
/* Sets the active foreground/background for subsequent stream writes.
 * Does NOT repaint existing cells. colour is 0..7, bright selects the high-intensity variant. reset returns to the theme colours. */
void fbcon_fg_set(uint8_t colour, bool bright);
void fbcon_fg_reset(void);
void fbcon_bg_set(uint8_t colour, bool bright);
void fbcon_bg_reset(void);
/*  flush / batching  */
/* Push pending cell updates. No-op-observable on a single-buffer fb. */
void fbcon_flush(void);
/* Force a full redraw of every cell (palette/theme changes use this). */
void fbcon_full_refresh(void);
/* Toggle automatic flush after each write. */
void fbcon_autoflush(bool on);
/*  clear  */
/* Full clear, cursor home. No-op before init. */
void fbcon_clear(void);
/* mute */
void fbcon_set_muted(bool state);
/*  theme  */
uint32_t fbcon_theme_bg(void);
uint32_t fbcon_theme_fg(void);
/* Writes the live palette and forces a full redraw. */
void fbcon_theme_set(uint32_t bg, uint32_t fg);

#endif
