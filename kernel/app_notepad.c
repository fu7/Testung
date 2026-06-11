#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "fs.h"
#include "string.h"
#include "heap.h"
#include "console.h"
#include "clipboard.h"
#include "notify.h"

#define NP_CAP  16384
#define TOOL_H  36
#define MARGIN  8
#define LINE_H  16
#define GUT     44

typedef struct {
    char path[96];
    char *buf;
    int len, cur;
    int scroll;                 /* first visible line */
    bool path_focus;
    bool find_focus;
    char find[40];
    char status[64];
} np_t;

static window_t *np_win;

/* ---------- text geometry helpers ---------- */

static int line_start(np_t *n, int line)
{
    int pos = 0, l = 0;
    while (l < line && pos < n->len) {
        if (n->buf[pos] == '\n')
            l++;
        pos++;
    }
    return pos;
}

static void cur_to_rowcol(np_t *n, int *row, int *col)
{
    int r = 0, c = 0;
    for (int i = 0; i < n->cur; i++) {
        if (n->buf[i] == '\n') {
            r++;
            c = 0;
        } else {
            c++;
        }
    }
    *row = r;
    *col = c;
}

static int rowcol_to_cur(np_t *n, int row, int col)
{
    int pos = line_start(n, row);
    while (col-- > 0 && pos < n->len && n->buf[pos] != '\n')
        pos++;
    return pos;
}

static int total_lines(np_t *n)
{
    int l = 1;
    for (int i = 0; i < n->len; i++)
        if (n->buf[i] == '\n')
            l++;
    return l;
}

/* ---------- file ops ---------- */

static void np_load(np_t *n)
{
    fs_node_t *f = fs_resolve(n->path);
    if (!f || f->type != FS_FILE) {
        ksprintf(n->status, "not found: %s", n->path);
        return;
    }
    n->len = f->size < NP_CAP - 1 ? (int)f->size : NP_CAP - 1;
    memcpy(n->buf, f->data, n->len);
    n->cur = 0;
    n->scroll = 0;
    ksprintf(n->status, "loaded %d bytes", n->len);
}

static void np_save(np_t *n)
{
    if (!n->path[0]) {
        strcpy(n->status, "enter a file path first");
        return;
    }
    fs_node_t *f = fs_resolve(n->path);
    if (!f)
        f = fs_create(n->path, FS_FILE);
    if (!f || f->type != FS_FILE) {
        strcpy(n->status, "cannot save there");
        return;
    }
    if (fs_write(f, n->buf, n->len, false) == 0)
        ksprintf(n->status, "saved %d bytes", n->len);
    else
        strcpy(n->status, "save failed");
}

/* ---------- drawing ---------- */

static void btn_rect(window_t *w, int i, int *x, int *y, int *bw, int *bh)
{
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    *x = cw - 8 - (2 - i) * 66;
    *y = 6;
    *bw = 60;
    *bh = 24;
}

static void on_draw(window_t *w, int cx, int cy)
{
    np_t *n = w->data;
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);

    gfx_fill(cx, cy, cw, ch, TH->surface);

    /* path field */
    int field_w = cw - 8 - 2 * 66 - 16;
    gfx_fill_rounded(cx + 8, cy + 6, field_w, 24, 6, TH->field);
    if (n->path_focus)
        gfx_rect(cx + 8, cy + 6, field_w, 24, theme_accent);
    gfx_text(cx + 16, cy + 10, n->path[0] ? n->path : "(file path)",
             n->path[0] ? TH->text : TH->text_dim);
    if (n->path_focus)
        gfx_fill(cx + 16 + gfx_text_w(n->path), cy + 9, 2, 18, theme_accent);

    /* buttons */
    static const char *labels[2] = { "Open", "Save" };
    for (int i = 0; i < 2; i++) {
        int bx, by, bw, bh;
        btn_rect(w, i, &bx, &by, &bw, &bh);
        gfx_fill_rounded(cx + bx, cy + by, bw, bh, 6,
                         i == 1 ? theme_accent : TH->field);
        gfx_text(cx + bx + (bw - gfx_text_w(labels[i])) / 2, cy + by + 4,
                 labels[i], i == 1 ? RGB(255, 255, 255) : TH->text);
    }

    /* text area */
    int rows = (ch - TOOL_H - MARGIN - 18) / LINE_H;
    int crow, ccol;
    cur_to_rowcol(n, &crow, &ccol);
    if (crow < n->scroll)
        n->scroll = crow;
    if (crow >= n->scroll + rows)
        n->scroll = crow - rows + 1;

    gfx_fill(cx + GUT - 4, cy + TOOL_H, 1, ch - TOOL_H - 22, TH->border);
    int tl_total = total_lines(n);
    int pos = line_start(n, n->scroll);
    for (int r = 0; r < rows && pos <= n->len; r++) {
        int y = cy + TOOL_H + MARGIN + r * LINE_H;
        if (n->scroll + r < tl_total) {
            char ln[8];
            ksprintf(ln, "%3d", n->scroll + r + 1);
            gfx_text(cx + 6, y, ln, TH->text_dim);
        }
        int look = pos;
        while (look < n->len && n->buf[look] == ' ')
            look++;
        u32 color = (look < n->len && n->buf[look] == '#')
                    ? RGB(110, 200, 120) : TH->text;
        int x = cx + GUT + MARGIN;
        while (pos < n->len && n->buf[pos] != '\n') {
            gfx_char(x, y, n->buf[pos], color);
            x += 8;
            pos++;
        }
        pos++;                          /* skip newline */
    }

    if (!n->path_focus) {
        int cxp = cx + GUT + MARGIN + ccol * 8;
        int cyp = cy + TOOL_H + MARGIN + (crow - n->scroll) * LINE_H;
        gfx_fill(cxp, cyp, 2, LINE_H, theme_accent);
    }

    /* find bar */
    if (n->find_focus) {
        gfx_fill_rounded(cx + 8, cy + ch - 46, 260, 24, 6, TH->field);
        gfx_rect(cx + 8, cy + ch - 46, 260, 24, theme_accent);
        char fb[56];
        ksprintf(fb, "find: %s", n->find);
        gfx_text(cx + 16, cy + ch - 42, fb, TH->text);
        gfx_text(cx + 280, cy + ch - 42, "Enter = next, Esc = close",
                 TH->text_dim);
    }

    /* status line */
    char info[96];
    ksprintf(info, "%s   ln %d/%d", n->status, crow + 1, total_lines(n));
    gfx_text(cx + MARGIN, cy + ch - 18, info, TH->text_dim);
}

/* ---------- input ---------- */

static void insert_char(np_t *n, char c)
{
    if (n->len >= NP_CAP - 1)
        return;
    memmove(n->buf + n->cur + 1, n->buf + n->cur, n->len - n->cur);
    n->buf[n->cur++] = c;
    n->len++;
}

static void do_find(np_t *n)
{
    int fl = strlen(n->find);
    if (!fl || n->len < fl)
        return;
    for (int st = n->cur + 1; st <= n->len - fl; st++)
        if (memcmp(n->buf + st, n->find, fl) == 0) {
            n->cur = st;
            ksprintf(n->status, "found '%s'", n->find);
            return;
        }
    for (int st = 0; st <= n->len - fl; st++)
        if (memcmp(n->buf + st, n->find, fl) == 0) {
            n->cur = st;
            ksprintf(n->status, "found '%s' (wrapped)", n->find);
            return;
        }
    ksprintf(n->status, "'%s' not found", n->find);
}

static void on_key(window_t *w, int key)
{
    np_t *n = w->data;

    if (key == KEY_CTRL('s')) {
        np_save(n);
        notify("Notepad", n->status);
        return;
    }
    if (key == KEY_CTRL('f')) {
        n->find_focus = !n->find_focus;
        return;
    }
    if (key == KEY_CTRL('c')) {
        int st = n->cur, en = n->cur;
        while (st > 0 && n->buf[st - 1] != '\n') st--;
        while (en < n->len && n->buf[en] != '\n') en++;
        clipboard_set(n->buf + st, en - st);
        strcpy(n->status, "line copied");
        return;
    }
    if (key == KEY_CTRL('v')) {
        const char *p = clipboard_get();
        for (; *p; p++)
            if ((*p >= 32 && *p < 127) || *p == '\n')
                insert_char(n, *p);
        strcpy(n->status, "pasted");
        return;
    }

    if (n->find_focus) {
        int fl = strlen(n->find);
        if (key == '\n')
            do_find(n);
        else if (key == 27)
            n->find_focus = false;
        else if (key == '\b') {
            if (fl > 0)
                n->find[fl - 1] = 0;
        } else if (key >= 32 && key < 127 && fl < (int)sizeof(n->find) - 1) {
            n->find[fl] = (char)key;
            n->find[fl + 1] = 0;
        }
        return;
    }

    if (n->path_focus) {
        int plen = strlen(n->path);
        if (key == '\n') {
            n->path_focus = false;
            np_load(n);
        } else if (key == 27 || key == '\t') {
            n->path_focus = false;
        } else if (key == '\b') {
            if (plen > 0)
                n->path[plen - 1] = 0;
        } else if (key >= 32 && key < 127 && plen < (int)sizeof(n->path) - 1) {
            n->path[plen] = (char)key;
            n->path[plen + 1] = 0;
        }
        return;
    }

    int row, col;
    switch (key) {
    case KEY_LEFT:
        if (n->cur > 0) n->cur--;
        break;
    case KEY_RIGHT:
        if (n->cur < n->len) n->cur++;
        break;
    case KEY_UP:
        cur_to_rowcol(n, &row, &col);
        if (row > 0)
            n->cur = rowcol_to_cur(n, row - 1, col);
        break;
    case KEY_DOWN:
        cur_to_rowcol(n, &row, &col);
        if (row < total_lines(n) - 1)
            n->cur = rowcol_to_cur(n, row + 1, col);
        break;
    case KEY_DEL:
        if (n->cur < n->len) {
            memmove(n->buf + n->cur, n->buf + n->cur + 1, n->len - n->cur - 1);
            n->len--;
        }
        break;
    case '\b':
        if (n->cur > 0) {
            memmove(n->buf + n->cur - 1, n->buf + n->cur, n->len - n->cur);
            n->cur--;
            n->len--;
        }
        break;
    case '\n':
        insert_char(n, '\n');
        break;
    case '\t':
        insert_char(n, ' ');
        insert_char(n, ' ');
        break;
    default:
        if (key >= 32 && key < 127)
            insert_char(n, (char)key);
        break;
    }
}

static void on_mouse(window_t *w, int mx, int my, int ev)
{
    if (ev != M_DOWN)
        return;
    np_t *n = w->data;
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    UNUSED(cx); UNUSED(cy); UNUSED(ch);

    if (my < TOOL_H) {
        int field_w = cw - 8 - 2 * 66 - 16;
        if (mx >= 8 && mx < 8 + field_w) {
            n->path_focus = true;
            return;
        }
        for (int i = 0; i < 2; i++) {
            int bx, by, bw, bh;
            btn_rect(w, i, &bx, &by, &bw, &bh);
            if (mx >= bx && mx < bx + bw && my >= by && my < by + bh) {
                n->path_focus = false;
                if (i == 0)
                    np_load(n);
                else
                    np_save(n);
                return;
            }
        }
        return;
    }

    n->path_focus = false;
    int row = n->scroll + (my - TOOL_H - MARGIN) / LINE_H;
    int col = (mx - GUT - MARGIN + 4) / 8;
    if (row < 0) row = 0;
    if (col < 0) col = 0;
    int tl = total_lines(n);
    if (row >= tl)
        row = tl - 1;
    n->cur = rowcol_to_cur(n, row, col);
}

static void on_close(window_t *w)
{
    np_t *n = w->data;
    kfree(n->buf);
    kfree(n);
    np_win = NULL;
}

void app_notepad(void)
{
    if (np_win) {
        wm_focus(np_win);
        return;
    }
    window_t *w = wm_create("Notepad", ICON_NOTEPAD, 620, 460);
    if (!w)
        return;
    np_t *n = kmalloc(sizeof(np_t));
    memset(n, 0, sizeof(*n));
    n->buf = kmalloc(NP_CAP);
    n->len = 0;
    strcpy(n->status, "new file");
    w->data = n;
    w->on_draw = on_draw;
    w->on_key = on_key;
    w->on_mouse = on_mouse;
    w->on_close = on_close;
    np_win = w;
}

void notepad_open(const char *path)
{
    app_notepad();
    if (!np_win)
        return;
    np_t *n = np_win->data;
    strncpy(n->path, path, sizeof(n->path) - 1);
    n->path[sizeof(n->path) - 1] = 0;
    np_load(n);
    wm_focus(np_win);
}
