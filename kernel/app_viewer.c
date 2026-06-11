#include "apps.h"
#include "wm.h"
#include "icons.h"
#include "gfx.h"
#include "theme.h"
#include "fs.h"
#include "string.h"
#include "heap.h"

#define GIM_MAGIC 0x49373647u          /* "G67I" */

typedef struct {
    u32 *img;
    int iw, ih;
    char path[96];
    char status[64];
} viewer_t;

static window_t *vw_win;

static void vw_load(viewer_t *v, const char *path)
{
    strncpy(v->path, path, sizeof(v->path) - 1);
    v->path[sizeof(v->path) - 1] = 0;

    fs_node_t *f = fs_resolve(path);
    if (!f || f->type != FS_FILE || f->size < 12) {
        ksprintf(v->status, "cannot open %s", path);
        return;
    }
    u32 *hdr = (u32 *)f->data;
    u32 w = hdr[1], h = hdr[2];
    if (hdr[0] != GIM_MAGIC || w == 0 || h == 0 || w > 4096 || h > 4096 ||
        f->size < 12 + w * h * 4) {
        strcpy(v->status, "not a valid .gim image");
        return;
    }
    u32 *img = kmalloc(w * h * 4);
    if (!img) {
        strcpy(v->status, "out of memory");
        return;
    }
    memcpy(img, f->data + 12, w * h * 4);
    kfree(v->img);
    v->img = img;
    v->iw = w;
    v->ih = h;
    ksprintf(v->status, "%s  (%dx%d)", path, (int)w, (int)h);
}

static void on_draw(window_t *w, int cx, int cy)
{
    viewer_t *v = w->data;
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);

    gfx_fill(cx, cy, cw, ch, TH->dark ? RGB(12, 13, 18) : RGB(235, 237, 242));
    gfx_text(cx + 8, cy + ch - 20, v->status, TH->text_dim);

    if (!v->img) {
        gfx_text(cx + (cw - gfx_text_w("Open a .gim file from Files or Paint")) / 2,
                 cy + ch / 2 - 8, "Open a .gim file from Files or Paint",
                 TH->text_dim);
        return;
    }

    int avail_w = cw - 16, avail_h = ch - 36;
    int dw = avail_w, dh = v->ih * avail_w / v->iw;
    if (dh > avail_h) {
        dh = avail_h;
        dw = v->iw * avail_h / v->ih;
    }
    if (dw > v->iw && dh > v->ih) {       /* don't upscale small images */
        dw = v->iw;
        dh = v->ih;
    }
    int dx = cx + (cw - dw) / 2, dy = cy + (avail_h - dh) / 2 + 8;
    gfx_fill_rounded(dx - 3, dy - 3, dw + 6, dh + 6, 4, TH->border);
    gfx_blit_scaled(dx, dy, dw, dh, v->img, v->iw, v->ih);
}

static void on_close(window_t *w)
{
    viewer_t *v = w->data;
    kfree(v->img);
    kfree(v);
    vw_win = NULL;
}

void app_viewer(void)
{
    if (vw_win) {
        wm_focus(vw_win);
        return;
    }
    window_t *w = wm_create("Image Viewer", ICON_VIEWER, 560, 460);
    if (!w)
        return;
    viewer_t *v = kmalloc(sizeof(viewer_t));
    memset(v, 0, sizeof(*v));
    strcpy(v->status, "no image loaded");
    w->data = v;
    w->on_draw = on_draw;
    w->on_close = on_close;
    vw_win = w;
}

void viewer_open(const char *path)
{
    app_viewer();
    if (!vw_win)
        return;
    vw_load(vw_win->data, path);
    wm_focus(vw_win);
}
