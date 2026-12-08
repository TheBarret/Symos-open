#ifndef EXT_FBCON_TUI_H
#define EXT_FBCON_TUI_H

/* codebase: 0.3.0 */

/* First call: takes the screen over from fbcon. Later calls: repaint every
 * frame and re-read the file list. Call after heap, fbcon and vfs init.
 * Never call it from an ISR or while the VFS lock is held.
 * Returns 0 on success, 1 screen unusable, 2 no memory, 3 no console slot. */
int tui_init(void);

#endif
