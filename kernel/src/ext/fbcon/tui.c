#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <lib/mem.h>
#include <lib/string.h>
#include <lib/measure.h>
#include <core/arch/pmm.h>
#include <core/arch/heap.h>
#include <core/dev/timer.h>
#include <core/dev/console.h>
#include <core/dev/rtc.h>
#include <core/dev/vfs.h>
#include <core/klog.h>
#include <core/kprintf.h>
#include <flanterm.h>
#include <core/services/loop.h>
#include <core/services/logger.h>
#include <ext/fbcon/fbcon.h>
#include <ext/fbcon/tui.h>



/* Fbcon TUI front-end
 * Three frames: file list | output
 *                         | input
 * The input box shows the console's unfinished line. A '\n' moves it up into
 * the output pane, so any shell that echoes through the console just works.
 *
 * A cell is (fg << 16) | code point. fg: 0 = theme, else 0x10 | bright<<3 | colour.
 */

/* codebase: 0.3.0 */

#define SIDE_MAX 32
#define BLANK    ((uint32_t)' ')

static uint32_t cols, rows, side_w;
static uint32_t pane_x, pane_w, out_h;   /* output interior; input shares x and w */
static uint32_t *out, *line;             /* out_h rows of pane_w, plus one row */
static uint32_t col;
static bool out_dirty, active;

/* parser state */
static uint8_t  esc, fg, utf_left;
static bool     bold;
static uint32_t utf_cp, arg[4], nargs;

/* drawing */

static void emit(const char *s, size_t n) { flanterm_write(fbcon_get_term(), s, n); }

static void at(uint32_t x, uint32_t y, const char *glyph) {
    fbcon_cursor_set(x, y);
    emit(glyph, strlen(glyph));
}

static void frame(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    uint32_t r = x + w - 1, b = y + h - 1;
    for (uint32_t i = x + 1; i < r; i++) { at(i, y, "─"); at(i, b, "─"); }
    for (uint32_t i = y + 1; i < b; i++) { at(x, i, "│"); at(r, i, "│"); }
    at(x, y, "┌"); at(r, y, "┐"); at(x, b, "└"); at(r, b, "┘");
}

static void paint_row(uint32_t x, uint32_t y, const uint32_t *cells, uint32_t n) {
    fbcon_cursor_set(x, y);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t cp = cells[i] & 0xFFFF;
        uint8_t f = (uint8_t)(cells[i] >> 16);
        if (f) fbcon_fg_set(f & 7, f & 8);
        else   fbcon_fg_reset();

        char u[3];
        size_t len = 1;
        if (cp < 0x80) {
            u[0] = (char)cp;
        } else if (cp < 0x800) {
            u[0] = (char)(0xC0 | (cp >> 6));
            u[1] = (char)(0x80 | (cp & 0x3F));
            len = 2;
        } else {
            u[0] = (char)(0xE0 | (cp >> 12));
            u[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            u[2] = (char)(0x80 | (cp & 0x3F));
            len = 3;
        }
        emit(u, len);
    }
    fbcon_fg_reset();
}

static void paint(void) {
    if (out_dirty) {
        out_dirty = false;
        for (uint32_t y = 0; y < out_h; y++)
            paint_row(pane_x, 1 + y, out + (size_t)y * pane_w, pane_w);
    }
    paint_row(pane_x, rows - 2, line, pane_w);
    fbcon_cursor_set(pane_x + (col < pane_w ? col : pane_w - 1), rows - 2);
    fbcon_flush();
}

/* text buffer */

static void fill(uint32_t *c, size_t n) { while (n--) *c++ = BLANK; }

static void commit_line(void) {
    memmove(out, out + pane_w, (size_t)(out_h - 1) * pane_w * sizeof *out);
    memcpy(out + (size_t)(out_h - 1) * pane_w, line, pane_w * sizeof *out);
    fill(line, pane_w);
    col = 0;
    out_dirty = true;
}

static void put(uint32_t cp) {
    if (col >= pane_w) commit_line();                 /* wrap */
    line[col++] = (uint32_t)fg << 16 | cp;
}

/* the small ANSI subset a log and a line editor need */

static void sgr(uint32_t p) {
    if (p == 0)                  { fg = 0; bold = false; }
    else if (p == 1)             bold = true;
    else if (p == 39)            fg = 0;
    else if (p >= 30 && p <= 37) fg = (uint8_t)(0x10 | (bold ? 8 : 0) | (p - 30));
    else if (p >= 90 && p <= 97) fg = (uint8_t)(0x18 | (p - 90));
}

static void csi(uint8_t c) {
    if (c >= '0' && c <= '9') {
        if (arg[nargs] < 1000) arg[nargs] = arg[nargs] * 10 + (c - '0');
        return;
    }
    if (c == ';') {
        if (nargs < 3) nargs++;
        arg[nargs] = 0;
        return;
    }
    if (c < 0x40) return;                             /* '?' and friends */

    uint32_t n = arg[0] ? arg[0] : 1;
    switch (c) {
    case 'm': for (uint32_t i = 0; i <= nargs; i++) sgr(arg[i]); break;
    case 'C': col = col + n < pane_w ? col + n : pane_w - 1; break;
    case 'D': col = n < col ? col - n : 0; break;
    case 'K': if (col < pane_w) fill(line + col, pane_w - col); break;
    case 'J':
        if (arg[0] == 2) {                            /* clear screen */
            fill(out, ((size_t)out_h + 1) * pane_w);
            col = 0;
            out_dirty = true;
        }
        break;
    }
    esc = 0;
}

static void feed(uint8_t c) {
    if (esc == 1) { esc = (c == '[') ? 2 : 0; nargs = 0; arg[0] = 0; return; }
    if (esc == 2) { csi(c); return; }

    if (c >= 0x80) {                                  /* UTF-8 */
        if ((c & 0xC0) == 0x80) {
            if (utf_left) {
                utf_cp = utf_cp << 6 | (c & 0x3F);
                if (--utf_left == 0)
                    put(utf_cp >= 0xA0 && utf_cp < 0x2600 ? utf_cp : '?');
            }
        } else if ((c & 0xE0) == 0xC0) { utf_cp = c & 0x1F; utf_left = 1; }
        else if ((c & 0xF0) == 0xE0)   { utf_cp = c & 0x0F; utf_left = 2; }
        else                           { utf_left = 0; put('?'); }
        return;
    }
    utf_left = 0;

    switch (c) {
    case 0x1B: esc = 1; break;
    case '\n': commit_line(); break;
    case '\r': col = 0; break;
    case '\b': if (col) col--; break;
    case '\t': do put(' '); while (col % 8 && col < pane_w); break;
    default:   if (c >= 0x20 && c < 0x7F) put(c);
    }
}

static void tui_write(const char *buf, size_t len) {
    for (size_t i = 0; i < len; i++) feed((uint8_t)buf[i]);
    paint();
}
/* console back-end */
static const struct port_output tui_sink = { "flanterm.tui", tui_write };

/* file list: the root directory, as of the last tui_init() */

static void draw_files(void) {
    uint32_t row[SIDE_MAX];
    uint32_t w = side_w - 2;
    char path[VFS_NAME_MAX + 2] = "/";
    size_t it = 0;

    for (uint32_t y = 0; y < rows - 2; y++) {
        fill(row, w);
        if (vfs_readdir("/", &it, path + 1)) {
            struct vfs_stat st;
            uint32_t i = 0;
            for (; i < w && path[1 + i]; i++) {
                uint8_t c = (uint8_t)path[1 + i];
                row[i] = (c >= 0x20 && c < 0x7F) ? c : '?';
            }
            if (i < w && vfs_stat(path, &st) == 0 && st.type == VFS_DIR)
                row[i] = '/';
        }
        paint_row(1, 1 + y, row, w);
    }
}

static void redraw(void) {
    fbcon_fg_reset();
    fbcon_bg_reset();
    fbcon_clear();
    frame(0, 0, side_w, rows);
    frame(side_w + 1, 0, cols - side_w - 1, rows - 4);
    frame(side_w + 1, rows - 3, cols - side_w - 1, 3);
    draw_files();
    out_dirty = true;
    paint();
}

/* updaters / headers */

static bool g_tui_enabled;
static char g_tui_header[127];

static void tui_update_metrics(void) {
    struct heap_stats h = heap_get_stats();
    struct pmm_stats  p = pmm_get_stats();
    struct loop_stats l = loop_get_stats();

    int hdr_len = ksnprintf(g_tui_header, sizeof(g_tui_header),
        "[heap: used %zu, free %zu, chunks: %zu, blocks %zu | pmm: used %zu, free %zu | tasks: %u]",
        h.bytes_used, h.bytes_free, h.chunks, h.blocks,
        p.total_frames, p.free_frames,
        (unsigned)l.tasks);

    /* dont use if malformed */
    if (hdr_len <= 0 || (size_t)hdr_len >= sizeof(g_tui_header)) {
        g_tui_header[0] = '\0';
        return;
    }
}

/* marquee */
static char   g_marquee[128];     /* text of the last log line */
static uint32_t g_marquee_off;    /* scroll offset, 0..len+gap */
static uint32_t g_marquee_len;    /* cached strlen(g_marquee) */

static void tui_pull_log_line(void) {
    char tmp[sizeof g_marquee];
    size_t n = log_last_line(tmp, sizeof tmp);
    if (n == 0) {                 /* nothing available: blank the slot */
        g_marquee[0] = '\0';
        g_marquee_len = 0;
        g_marquee_off = 0;
        return;
    }
    if (n != g_marquee_len || memcmp(tmp, g_marquee, n) != 0) {
        memcpy(g_marquee, tmp, n + 1);
        g_marquee_len = (uint32_t)n;
        g_marquee_off = 0;        /* restart scroll when the message changes */
    }
}

static void tui_draw_headers(void) {
    if (!active || fbcon_get_term() == NULL) return;

    uint32_t fx = side_w + 1;
    uint32_t fw = cols - side_w - 1;
    if (fw < 14 || rows < 5) return;

    uint32_t slot_w = fw - 4;          /* cells available inside the frame */
    uint32_t start  = fx + 2;

    /* Clear the slot so stale glyphs never linger */
    fbcon_fg_reset();
    for (uint32_t i = 0; i < slot_w; i++) at(start + i, 0, " ");

    if (g_marquee_len == 0) {
        /* nothing to show; leave the slot blank */
    } else {
        /* classic ticker: text, a gap, then loop */
        const char gap[] = "   ***   ";
        uint32_t gap_len = sizeof(gap) - 1;
        uint32_t period  = g_marquee_len + gap_len;
        uint32_t off     = g_marquee_off % period;

        for (uint32_t i = 0; i < slot_w; i++) {
            uint32_t p = (off + i) % period;
            char ch;
            if (p < g_marquee_len)      ch = g_marquee[p];
            else if (p < period)        ch = gap[p - g_marquee_len];
            else                        ch = ' ';
            if (ch == '\0') ch = ' ';
            char s[2] = { ch, '\0' };
            at(start + i, 0, s);
        }
    }

    fbcon_cursor_set(pane_x + (col < pane_w ? col : pane_w - 1), rows - 2);
    fbcon_flush();
}

static uint32_t tui_refresh(void *ctx, uint32_t budget) {
    (void)ctx;
    (void)budget;

    tui_pull_log_line();

    if (g_marquee_len > 0) {
        uint32_t gap_len = sizeof("   ***   ") - 1;
        uint32_t period  = g_marquee_len + gap_len;
        g_marquee_off = (g_marquee_off + 1) % period;
    }

    tui_draw_headers();
    return 1;
}

/* init */

int tui_init(void) {
    if (active) { redraw(); return 0; }

    cols = fbcon_cols();                              /* 0 if fbcon is not up */
    rows = fbcon_rows();
    if (cols < 40 || rows < 10) return 1;

    side_w = cols / 5;
    if (side_w < 12)       side_w = 12;
    if (side_w > SIDE_MAX) side_w = SIDE_MAX;
    pane_x = side_w + 2;
    pane_w = cols - side_w - 3;
    out_h  = rows - 6;

    size_t cells = ((size_t)out_h + 1) * pane_w;
    out = kmalloc(cells * sizeof *out);
    if (!out) return 2;
    line = out + (size_t)out_h * pane_w;
    fill(out, cells);

    fbcon_autoflush(false);
    redraw();

    if (console_register(&tui_sink) != CONSOLE_OK) {  /* also replays boot history */
        klog_error("console_register() failed, tui_sink is not subscribed!\n");
        fbcon_autoflush(true);
        fbcon_clear();
        kfree(out);
        return 3;
    }
    fbcon_set_muted(true);
    active = true;
    /* prepare task for loop.h */
    if (!g_tui_enabled) {
        static struct task t_uptime;
        t_uptime = (struct task){
            .name = "flanterm",
            .run = tui_refresh,
            .ctx = NULL,
            .budget = 16,
            .period = 1000,
            .limit_ticks = 0,
        };
        if (loop_add(&t_uptime)) { g_tui_enabled = true; }
    }
    /* initialize metrics */
    tui_update_metrics();
    tui_draw_headers();

    klog_info("Loading TUI console...\n");
    return 0;
}
