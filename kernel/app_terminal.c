#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "console.h"
#include "shell.h"
#include "fs.h"
#include "string.h"
#include "heap.h"
#include "clipboard.h"

#define PAD 8

typedef struct {
    int cols, rows;
    char *grid;
    int cr, cc;                 /* cursor row/col */
    char line[256];
    int len;
} term_t;

static window_t *term_win;
static term_t *sink_term;       /* routing target for console output */

static void term_scroll(term_t *t)
{
    memmove(t->grid, t->grid + t->cols, (t->rows - 1) * t->cols);
    memset(t->grid + (t->rows - 1) * t->cols, ' ', t->cols);
    t->cr = t->rows - 1;
}

static void term_putc(term_t *t, char c)
{
    switch (c) {
    case '\n':
        t->cc = 0;
        t->cr++;
        break;
    case '\r':
        t->cc = 0;
        break;
    case '\b':
        if (t->cc > 0) {
            t->cc--;
            t->grid[t->cr * t->cols + t->cc] = ' ';
        }
        break;
    case '\t':
        t->cc = (t->cc + 8) & ~7;
        if (t->cc >= t->cols) { t->cc = 0; t->cr++; }
        break;
    default:
        t->grid[t->cr * t->cols + t->cc] = c;
        if (++t->cc >= t->cols) { t->cc = 0; t->cr++; }
        break;
    }
    if (t->cr >= t->rows)
        term_scroll(t);
}

static void term_print(term_t *t, const char *s)
{
    while (*s)
        term_putc(t, *s++);
}

static void sink(char c)
{
    if (sink_term)
        term_putc(sink_term, c);
}

static void prompt(term_t *t)
{
    char path[256];
    fs_full_path(fs_cwd(), path, sizeof(path));
    term_print(t, "vali@glass67:");
    term_print(t, path);
    term_print(t, "$ ");
}

static void on_draw(window_t *w, int cx, int cy)
{
    term_t *t = w->data;
    int cw, ch, x0, y0;
    wm_content_rect(w, &x0, &y0, &cw, &ch);
    gfx_fill(cx, cy, cw, ch, TH->dark ? RGB(14, 15, 20) : RGB(252, 252, 254));

    u32 fg = TH->dark ? RGB(220, 224, 232) : RGB(30, 32, 40);
    for (int r = 0; r < t->rows; r++)
        for (int c = 0; c < t->cols; c++) {
            char ch2 = t->grid[r * t->cols + c];
            if (ch2 != ' ')
                gfx_char(cx + PAD + c * 8, cy + PAD + r * 16, ch2, fg);
        }
    /* block cursor */
    gfx_blend(cx + PAD + t->cc * 8, cy + PAD + t->cr * 16, 8, 16,
              theme_accent, 180);
}

static void on_key(window_t *w, int key)
{
    term_t *t = w->data;
    if (key == '\n') {
        term_putc(t, '\n');
        t->line[t->len] = 0;
        if (t->len > 0) {
            if (strcmp(t->line, "clear") == 0) {
                memset(t->grid, ' ', t->cols * t->rows);
                t->cr = t->cc = 0;
            } else {
                sink_term = t;
                console_set_hook(sink);
                shell_execute(t->line);
                console_set_hook(NULL);
                sink_term = NULL;
            }
        }
        t->len = 0;
        prompt(t);
        return;
    }
    if (key == '\b') {
        if (t->len > 0) {
            t->len--;
            term_putc(t, '\b');
        }
        return;
    }
    if (key == KEY_CTRL('v')) {
        const char *p = clipboard_get();
        for (; *p; p++)
            if (*p >= 32 && *p < 127 && t->len < (int)sizeof(t->line) - 1) {
                t->line[t->len++] = *p;
                term_putc(t, *p);
            }
        return;
    }
    if (key >= 32 && key < 127 && t->len < (int)sizeof(t->line) - 1) {
        t->line[t->len++] = (char)key;
        term_putc(t, (char)key);
    }
}

static void on_resize(window_t *w)
{
    term_t *t = w->data;
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    int nc = (cw - 2 * PAD) / 8;
    int nr = (ch - 2 * PAD) / 16;
    if (nc < 8) nc = 8;
    if (nr < 2) nr = 2;
    if (nc == t->cols && nr == t->rows)
        return;
    char *ng = kmalloc(nc * nr);
    if (!ng)
        return;
    memset(ng, ' ', nc * nr);
    int copy_r = nr < t->rows ? nr : t->rows;
    int copy_c = nc < t->cols ? nc : t->cols;
    for (int r = 0; r < copy_r; r++)
        memcpy(ng + r * nc, t->grid + r * t->cols, copy_c);
    kfree(t->grid);
    t->grid = ng;
    t->cols = nc;
    t->rows = nr;
    if (t->cr >= nr) t->cr = nr - 1;
    if (t->cc >= nc) t->cc = nc - 1;
}

static void on_close(window_t *w)
{
    term_t *t = w->data;
    kfree(t->grid);
    kfree(t);
    term_win = NULL;
}

void app_terminal(void)
{
    if (term_win) {
        wm_focus(term_win);
        return;
    }
    window_t *w = wm_create("Terminal", ICON_TERMINAL, 680, 440);
    if (!w)
        return;
    term_t *t = kmalloc(sizeof(term_t));
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    t->cols = (cw - 2 * PAD) / 8;
    t->rows = (ch - 2 * PAD) / 16;
    t->grid = kmalloc(t->cols * t->rows);
    memset(t->grid, ' ', t->cols * t->rows);
    t->cr = t->cc = 0;
    t->len = 0;

    w->data = t;
    w->on_draw = on_draw;
    w->on_key = on_key;
    w->on_close = on_close;
    w->on_resize = on_resize;
    term_win = w;

    term_print(t, "Glass 67 terminal -- type 'help' for commands\n\n");
    prompt(t);
}
