#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "string.h"
#include "heap.h"
#include "gui.h"
#include "fs.h"
#include "notify.h"

#define TOOL_H 38

static const u32 palette[10] = {
    0x000000, 0xFFFFFF, 0xD63838, 0xF08C32, 0xF5D246,
    0x46B45A, 0x3C8CE6, 0x7850DC, 0xE664A0, 0x8B5A2B,
};
static const int brushes[3] = { 2, 5, 10 };

typedef struct {
    u32 *canvas;
    int cw, ch;
    int color_idx;
    int brush_idx;
    int last_x, last_y;
    bool drawing;
} pt_t;

static window_t *pt_win;

static void paint_save(pt_t *p);

static void dot(pt_t *p, int x, int y)
{
    int r = brushes[p->brush_idx];
    u32 c = palette[p->color_idx];
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) {
            if (i * i + j * j > r * r)
                continue;
            int px = x + i, py = y + j;
            if (px >= 0 && px < p->cw && py >= 0 && py < p->ch)
                p->canvas[py * p->cw + px] = c;
        }
}

static void stroke(pt_t *p, int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int steps = adx > ady ? adx : ady;
    if (steps == 0) {
        dot(p, x1, y1);
        return;
    }
    for (int i = 0; i <= steps; i++)
        dot(p, x0 + dx * i / steps, y0 + dy * i / steps);
}

static void on_draw(window_t *w, int cx, int cy)
{
    pt_t *p = w->data;
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);

    /* toolbar */
    gfx_fill(cx, cy, cw, TOOL_H, TH->surface);
    for (int i = 0; i < 10; i++) {
        int sx = cx + 8 + i * 30;
        gfx_fill_rounded(sx, cy + 7, 24, 24, 6, palette[i]);
        if (i == p->color_idx)
            gfx_rect(sx - 1, cy + 6, 26, 26, theme_accent);
    }
    for (int i = 0; i < 3; i++) {
        int sx = cx + 8 + 10 * 30 + 12 + i * 30;
        int r = brushes[i];
        if (i == p->brush_idx)
            gfx_blend_rounded(sx - 3, cy + 6, 26, 26, 6, theme_accent, 90);
        for (int j = -r; j <= r; j++)
            for (int k = -r; k <= r; k++)
                if (k * k + j * j <= r * r)
                    gfx_pixel(sx + 10 + k, cy + 19 + j, TH->text);
    }
    int clear_x = cx + cw - 66;
    gfx_fill_rounded(clear_x, cy + 7, 58, 24, 6, TH->field);
    gfx_text(clear_x + (58 - gfx_text_w("Clear")) / 2, cy + 11, "Clear", TH->text);
    gfx_fill_rounded(cx + cw - 124, cy + 7, 52, 24, 6, theme_accent);
    gfx_text(cx + cw - 124 + (52 - gfx_text_w("Save")) / 2, cy + 11, "Save",
             RGB(255, 255, 255));
    gfx_fill_rounded(cx + cw - 182, cy + 7, 52, 24, 6, TH->field);
    gfx_text(cx + cw - 182 + (52 - gfx_text_w("Wall")) / 2, cy + 11, "Wall",
             TH->text);

    /* canvas */
    gfx_blit(cx, cy + TOOL_H, p->cw, p->ch, p->canvas, p->cw);
}

static void on_mouse(window_t *w, int mx, int my, int ev)
{
    pt_t *p = w->data;
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    UNUSED(cx); UNUSED(cy); UNUSED(ch);

    if (my < TOOL_H) {
        if (ev != M_DOWN)
            return;
        p->drawing = false;
        for (int i = 0; i < 10; i++)
            if (mx >= 8 + i * 30 && mx < 8 + i * 30 + 24 && my >= 7 && my < 31) {
                p->color_idx = i;
                return;
            }
        for (int i = 0; i < 3; i++) {
            int sx = 8 + 10 * 30 + 12 + i * 30;
            if (mx >= sx - 3 && mx < sx + 23 && my >= 6 && my < 32) {
                p->brush_idx = i;
                return;
            }
        }
        if (mx >= cw - 66 && mx < cw - 8 && my >= 7 && my < 31)
            for (int i = 0; i < p->cw * p->ch; i++)
                p->canvas[i] = 0xFFFFFF;
        if (mx >= cw - 124 && mx < cw - 72 && my >= 7 && my < 31)
            paint_save(p);
        if (mx >= cw - 182 && mx < cw - 130 && my >= 7 && my < 31)
            gui_set_wallpaper_image(p->canvas, p->cw, p->ch);
        return;
    }

    int x = mx, y = my - TOOL_H;
    if (ev == M_DOWN) {
        dot(p, x, y);
        p->last_x = x;
        p->last_y = y;
        p->drawing = true;
    } else if (ev == M_DRAG && p->drawing) {
        stroke(p, p->last_x, p->last_y, x, y);
        p->last_x = x;
        p->last_y = y;
    } else if (ev == M_UP) {
        p->drawing = false;
    }
}

#define GIM_MAGIC 0x49373647u

static void paint_save(pt_t *p)
{
    fs_create("/home/vali/pictures", FS_DIR);    /* ok if it exists */
    char path[64];
    for (int i = 1; i < 100; i++) {
        ksprintf(path, "/home/vali/pictures/drawing-%d.gim", i);
        if (!fs_resolve(path))
            break;
    }
    fs_node_t *f = fs_create(path, FS_FILE);
    if (!f) {
        notify("Paint", "could not create the file");
        return;
    }
    u32 bytes = 12 + p->cw * p->ch * 4;
    u8 *buf = kmalloc(bytes);
    if (!buf) {
        notify("Paint", "out of memory saving image");
        return;
    }
    u32 *hdr = (u32 *)buf;
    hdr[0] = GIM_MAGIC;
    hdr[1] = p->cw;
    hdr[2] = p->ch;
    memcpy(buf + 12, p->canvas, p->cw * p->ch * 4);
    int rc = fs_write(f, (char *)buf, bytes, false);
    kfree(buf);
    char msg[80];
    if (rc == 0)
        ksprintf(msg, "saved %s", path);
    else
        ksprintf(msg, "save failed");
    notify("Paint", msg);
}

static void on_resize(window_t *w)
{
    pt_t *p = w->data;
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    int nw = cw, nh = ch - TOOL_H;
    if (nw == p->cw && nh == p->ch)
        return;
    u32 *nc = kmalloc(nw * nh * 4);
    if (!nc)
        return;
    for (int i = 0; i < nw * nh; i++)
        nc[i] = 0xFFFFFF;
    int copy_w = nw < p->cw ? nw : p->cw;
    int copy_h = nh < p->ch ? nh : p->ch;
    for (int y = 0; y < copy_h; y++)
        memcpy(nc + y * nw, p->canvas + y * p->cw, copy_w * 4);
    kfree(p->canvas);
    p->canvas = nc;
    p->cw = nw;
    p->ch = nh;
}

static void on_close(window_t *w)
{
    pt_t *p = w->data;
    kfree(p->canvas);
    kfree(p);
    pt_win = NULL;
}

void app_paint(void)
{
    if (pt_win) {
        wm_focus(pt_win);
        return;
    }
    window_t *w = wm_create("Paint", ICON_PAINT, 640, 480);
    if (!w)
        return;
    pt_t *p = kmalloc(sizeof(pt_t));
    memset(p, 0, sizeof(*p));
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    p->cw = cw;
    p->ch = ch - TOOL_H;
    p->canvas = kmalloc(p->cw * p->ch * 4);
    for (int i = 0; i < p->cw * p->ch; i++)
        p->canvas[i] = 0xFFFFFF;
    p->color_idx = 6;
    p->brush_idx = 1;

    w->min_w = 640;
    w->min_h = 300;
    w->data = p;
    w->on_draw = on_draw;
    w->on_mouse = on_mouse;
    w->on_close = on_close;
    w->on_resize = on_resize;
    pt_win = w;
}
