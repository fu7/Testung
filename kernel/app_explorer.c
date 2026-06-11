#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "fs.h"
#include "string.h"
#include "heap.h"
#include "timer.h"
#include "console.h"
#include "gui.h"

#define TOOL_H 36
#define PATH_H 26
#define ROW_H  24
#define LIST_Y (TOOL_H + PATH_H)
#define MAX_ROWS 128

typedef struct {
    fs_node_t *dir;
    int sel;                    /* index into rows, -1 none */
    int scroll;
    u32 last_tick;
    int last_idx;
    char status[64];
    int press_mx, press_my;
    bool drag_sent;
} exp_t;

static window_t *exp_win;

/* rows: index 0 is ".." unless at root, then children in order */
static int build_rows(exp_t *e, fs_node_t **rows)
{
    int n = 0;
    if (e->dir != fs_root())
        rows[n++] = NULL;               /* ".." */
    for (fs_node_t *c = e->dir->child; c && n < MAX_ROWS; c = c->next)
        rows[n++] = c;
    return n;
}

static void node_path(fs_node_t *dir, const char *name, char *out, int cap)
{
    fs_full_path(dir, out, cap - 40);
    if (strcmp(out, "/") != 0)
        strcat(out, "/");
    strcat(out, name);
}

static const char *btn_labels[4] = { "New file", "New dir", "Delete", "Open" };

static void btn_rect(int i, int *x, int *y, int *w, int *h)
{
    *x = 8 + i * 96;
    *y = 6;
    *w = 90;
    *h = 24;
}

static void on_draw(window_t *win, int cx, int cy)
{
    exp_t *e = win->data;
    int x0, y0, cw, ch;
    wm_content_rect(win, &x0, &y0, &cw, &ch);

    gfx_fill(cx, cy, cw, ch, TH->surface);

    /* toolbar */
    for (int i = 0; i < 4; i++) {
        int bx, by, bw, bh;
        btn_rect(i, &bx, &by, &bw, &bh);
        gfx_fill_rounded(cx + bx, cy + by, bw, bh, 6, TH->field);
        gfx_text(cx + bx + (bw - gfx_text_w(btn_labels[i])) / 2, cy + by + 4,
                 btn_labels[i], TH->text);
    }
    gfx_text(cx + 8 + 4 * 96, cy + 10, e->status, TH->text_dim);

    /* path bar */
    char path[256];
    fs_full_path(e->dir, path, sizeof(path));
    gfx_fill_rounded(cx + 8, cy + TOOL_H, cw - 16, PATH_H - 6, 6, TH->field);
    gfx_text(cx + 16, cy + TOOL_H + 2, path, TH->text_dim);

    /* file list */
    fs_node_t *rows[MAX_ROWS];
    int n = build_rows(e, rows);
    int visible = (ch - LIST_Y - 4) / ROW_H;
    if (e->scroll > n - visible) e->scroll = n - visible;
    if (e->scroll < 0) e->scroll = 0;

    for (int i = e->scroll; i < n && i < e->scroll + visible; i++) {
        int ry = cy + LIST_Y + (i - e->scroll) * ROW_H;
        if (i == e->sel)
            gfx_blend_rounded(cx + 6, ry, cw - 12, ROW_H - 2, 5, theme_accent, 70);

        fs_node_t *nd = rows[i];
        if (!nd) {
            icon_draw(ICON_EXPLORER, cx + 12, ry + 4, 16);
            gfx_text(cx + 38, ry + 4, "..", TH->text);
            continue;
        }
        if (nd->type == FS_DIR)
            icon_draw(ICON_EXPLORER, cx + 12, ry + 4, 16);
        else
            icon_draw(ICON_NOTEPAD, cx + 12, ry + 4, 16);
        gfx_text(cx + 38, ry + 4, nd->name, TH->text);
        if (nd->type == FS_FILE) {
            char sz[24];
            ksprintf(sz, "%u B", nd->size);
            gfx_text(cx + cw - 16 - gfx_text_w(sz), ry + 4, sz, TH->text_dim);
        }
    }
}

static void open_row(exp_t *e, fs_node_t **rows, int n, int idx)
{
    if (idx < 0 || idx >= n)
        return;
    fs_node_t *nd = rows[idx];
    if (!nd) {                          /* ".." */
        e->dir = e->dir->parent;
        e->sel = -1;
        e->scroll = 0;
        return;
    }
    if (nd->type == FS_DIR) {
        e->dir = nd;
        e->sel = -1;
        e->scroll = 0;
    } else {
        char path[256];
        node_path(nd->parent, nd->name, path, sizeof(path));
        int n2 = strlen(path);
        if (n2 > 4 && strcmp(path + n2 - 4, ".gim") == 0)
            viewer_open(path);
        else
            notepad_open(path);
    }
}

static void fresh_name(exp_t *e, bool dir, char *out, int cap)
{
    char path[256];
    for (int i = 1; i < 100; i++) {
        ksprintf(out, dir ? "folder-%d" : "note-%d.txt", i);
        node_path(e->dir, out, path, sizeof(path));
        if (!fs_resolve(path))
            return;
    }
    strncpy(out, dir ? "folder-x" : "note-x.txt", cap);
}

static void toolbar_click(window_t *win, exp_t *e, int mx, int my)
{
    fs_node_t *rows[MAX_ROWS];
    int n = build_rows(e, rows);
    char name[40], path[256];

    for (int i = 0; i < 4; i++) {
        int bx, by, bw, bh;
        btn_rect(i, &bx, &by, &bw, &bh);
        if (mx < bx || mx >= bx + bw || my < by || my >= by + bh)
            continue;
        switch (i) {
        case 0:
        case 1:
            fresh_name(e, i == 1, name, sizeof(name));
            node_path(e->dir, name, path, sizeof(path));
            if (fs_create(path, i == 1 ? FS_DIR : FS_FILE))
                ksprintf(e->status, "created %s", name);
            else
                strcpy(e->status, "create failed");
            break;
        case 2:
            if (e->sel >= 0 && e->sel < n && rows[e->sel]) {
                node_path(e->dir, rows[e->sel]->name, path, sizeof(path));
                if (fs_remove(path) == 0) {
                    strcpy(e->status, "deleted");
                    e->sel = -1;
                } else {
                    strcpy(e->status, "delete failed");
                }
            }
            break;
        case 3:
            open_row(e, rows, n, e->sel);
            break;
        }
        UNUSED(win);
        return;
    }
}

static void on_mouse(window_t *win, int mx, int my, int ev)
{
    exp_t *e = win->data;

    if (ev == M_WHEEL) {
        e->scroll += wm_wheel;
        return;
    }
    if (ev == M_DRAG && !e->drag_sent && e->sel >= 0) {
        int ddx = mx - e->press_mx, ddy = my - e->press_my;
        if (ddx * ddx + ddy * ddy > 196) {
            fs_node_t *rows[MAX_ROWS];
            int n = build_rows(e, rows);
            if (e->sel < n && rows[e->sel] && rows[e->sel]->type == FS_FILE) {
                char path[256];
                node_path(e->dir, rows[e->sel]->name, path, sizeof(path));
                gui_drag_file(path);
            }
            e->drag_sent = true;
        }
        return;
    }
    if (ev != M_DOWN)
        return;
    e->press_mx = mx;
    e->press_my = my;
    e->drag_sent = false;

    if (my < TOOL_H) {
        toolbar_click(win, e, mx, my);
        return;
    }
    if (my < LIST_Y)
        return;

    fs_node_t *rows[MAX_ROWS];
    int n = build_rows(e, rows);
    int idx = e->scroll + (my - LIST_Y) / ROW_H;
    if (idx >= n) {
        e->sel = -1;
        return;
    }
    u32 now = timer_ticks();
    if (idx == e->last_idx && now - e->last_tick < 45) {
        open_row(e, rows, n, idx);
        e->last_tick = 0;
        return;
    }
    e->sel = idx;
    e->last_idx = idx;
    e->last_tick = now;
    e->status[0] = 0;
}

static void on_key(window_t *win, int key)
{
    exp_t *e = win->data;
    fs_node_t *rows[MAX_ROWS];
    int n = build_rows(e, rows);

    if (key == KEY_UP && e->sel > 0)
        e->sel--;
    else if (key == KEY_DOWN && e->sel < n - 1)
        e->sel++;
    else if (key == '\n')
        open_row(e, rows, n, e->sel);
    else if (key == KEY_DEL && e->sel >= 0 && e->sel < n && rows[e->sel]) {
        char path[256];
        node_path(e->dir, rows[e->sel]->name, path, sizeof(path));
        fs_remove(path);
        e->sel = -1;
    }
    if (e->sel >= 0) {
        int cx, cy, cw, ch;
        wm_content_rect(win, &cx, &cy, &cw, &ch);
        int visible = (ch - LIST_Y - 4) / ROW_H;
        if (e->sel < e->scroll)
            e->scroll = e->sel;
        if (e->sel >= e->scroll + visible)
            e->scroll = e->sel - visible + 1;
    }
}

static void on_close(window_t *win)
{
    kfree(win->data);
    exp_win = NULL;
}

void app_explorer(void)
{
    if (exp_win) {
        wm_focus(exp_win);
        return;
    }
    window_t *w = wm_create("Files", ICON_EXPLORER, 560, 420);
    if (!w)
        return;
    exp_t *e = kmalloc(sizeof(exp_t));
    memset(e, 0, sizeof(*e));
    e->dir = fs_resolve("/home/vali");
    if (!e->dir)
        e->dir = fs_root();
    e->sel = -1;
    w->data = e;
    w->on_draw = on_draw;
    w->on_mouse = on_mouse;
    w->on_key = on_key;
    w->on_close = on_close;
    exp_win = w;
}
