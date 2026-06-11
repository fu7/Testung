#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "string.h"

#define RADIUS 9
#define BTN_W  44

static window_t windows[WM_MAX];
window_t *wm_order[WM_MAX];
int wm_count;

window_t *wm_hover_win;
int wm_hover_btn;
int wm_wheel;

static int cascade;

window_t *wm_create(const char *title, int icon, int w, int h)
{
    window_t *win = NULL;
    for (int i = 0; i < WM_MAX; i++)
        if (!windows[i].used) {
            win = &windows[i];
            break;
        }
    if (!win || wm_count >= WM_MAX)
        return NULL;

    memset(win, 0, sizeof(*win));
    win->used = true;
    win->resizable = true;
    win->min_w = 260;
    win->min_h = 160;
    win->w = w;
    win->h = h;
    win->x = 70 + cascade * 36;
    win->y = 48 + cascade * 30;
    cascade = (cascade + 1) % 6;
    if (win->x + w > gfx_w())
        win->x = gfx_w() - w - 10;
    if (win->y + h > gfx_h() - 60)
        win->y = 24;
    if (win->x < 0) win->x = 0;
    if (win->y < 0) win->y = 0;
    strncpy(win->title, title, sizeof(win->title) - 1);
    win->icon = icon;

    wm_order[wm_count++] = win;
    return win;
}

static int order_index(window_t *win)
{
    for (int i = 0; i < wm_count; i++)
        if (wm_order[i] == win)
            return i;
    return -1;
}

void wm_close(window_t *win)
{
    int i = order_index(win);
    if (i < 0)
        return;
    if (win->on_close)
        win->on_close(win);
    for (; i < wm_count - 1; i++)
        wm_order[i] = wm_order[i + 1];
    wm_count--;
    win->used = false;
}

void wm_focus(window_t *win)
{
    int i = order_index(win);
    if (i < 0)
        return;
    for (; i < wm_count - 1; i++)
        wm_order[i] = wm_order[i + 1];
    wm_order[wm_count - 1] = win;
    win->minimized = false;
}

window_t *wm_focused(void)
{
    for (int i = wm_count - 1; i >= 0; i--)
        if (!wm_order[i]->minimized)
            return wm_order[i];
    return NULL;
}

window_t *wm_find_icon(int icon)
{
    for (int i = wm_count - 1; i >= 0; i--)
        if (wm_order[i]->icon == icon)
            return wm_order[i];
    return NULL;
}

window_t *wm_window_at(int x, int y)
{
    for (int i = wm_count - 1; i >= 0; i--) {
        window_t *w = wm_order[i];
        if (w->minimized)
            continue;
        if (x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + w->h)
            return w;
    }
    return NULL;
}

bool wm_in_titlebar(window_t *w, int x, int y)
{
    return x >= w->x && x < w->x + w->w && y >= w->y && y < w->y + TITLE_H;
}

int wm_titlebar_button(window_t *w, int x, int y)
{
    if (y < w->y || y >= w->y + TITLE_H)
        return 0;
    if (x >= w->x + w->w - BTN_W && x < w->x + w->w)
        return 1;
    if (x >= w->x + w->w - 2 * BTN_W && x < w->x + w->w - BTN_W)
        return 2;
    return 0;
}

void wm_content_rect(window_t *w, int *cx, int *cy, int *cw, int *ch)
{
    *cx = w->x + 1;
    *cy = w->y + TITLE_H;
    *cw = w->w - 2;
    *ch = w->h - TITLE_H - 1;
}

static void draw_window(window_t *w, bool focused)
{
    int x = w->x, y = w->y, ww = w->w, hh = w->h;

    /* soft shadow */
    gfx_blend_rounded(x - 4, y - 2, ww + 8, hh + 8, RADIUS + 4, RGB(0, 0, 0), 36);
    gfx_blend_rounded(x - 2, y - 1, ww + 4, hh + 4, RADIUS + 2, RGB(0, 0, 0), 48);

    /* frame and title bar */
    gfx_fill_rounded(x, y, ww, hh, RADIUS, focused ? TH->accent : TH->border);
    u32 tb = focused ? TH->titlebar : TH->titlebar_unfocused;
    gfx_fill_rounded(x + 1, y + 1, ww - 2, hh - 2, RADIUS - 1, tb);

    /* content background (squares off the title bar's bottom rounding) */
    gfx_fill(x + 1, y + TITLE_H, ww - 2, hh - TITLE_H - RADIUS, TH->surface);
    gfx_fill_rounded(x + 1, y + hh - 1 - 2 * RADIUS, ww - 2, 2 * RADIUS,
                     RADIUS - 1, TH->surface);

    /* icon + title */
    icon_draw(w->icon, x + 11, y + 8, 18);
    gfx_text(x + 38, y + (TITLE_H - 16) / 2, w->title,
             focused ? TH->text : TH->text_dim);

    /* minimize + close buttons */
    int bx = x + ww - 2 * BTN_W;
    if (wm_hover_win == w && wm_hover_btn == 2)
        gfx_blend(bx, y + 1, BTN_W, TITLE_H - 1, TH->hover, 26);
    gfx_fill(bx + BTN_W / 2 - 5, y + TITLE_H / 2, 10, 2, TH->text_dim);

    bx = x + ww - BTN_W;
    if (wm_hover_win == w && wm_hover_btn == 1) {
        gfx_fill(bx, y + 1, BTN_W - RADIUS, TITLE_H - 1, TH->close_hover);
        gfx_fill_rounded(bx + BTN_W - 2 * RADIUS - 1, y + 1, 2 * RADIUS,
                         TITLE_H - 1, RADIUS - 1, TH->close_hover);
        gfx_fill(bx + BTN_W - 2 * RADIUS - 1, y + 1, RADIUS, TITLE_H - 1,
                 TH->close_hover);
    }
    u32 xc = (wm_hover_win == w && wm_hover_btn == 1) ? RGB(255, 255, 255)
                                                      : TH->text_dim;
    int cxm = bx + BTN_W / 2, cym = y + TITLE_H / 2;
    for (int i = -4; i <= 4; i++) {
        gfx_pixel(cxm + i, cym + i, xc);
        gfx_pixel(cxm + i + 1, cym + i, xc);
        gfx_pixel(cxm + i, cym - i, xc);
        gfx_pixel(cxm + i + 1, cym - i, xc);
    }

    /* content */
    if (w->on_draw) {
        int cx, cy, cw, ch;
        wm_content_rect(w, &cx, &cy, &cw, &ch);
        gfx_set_clip(cx, cy, cw, ch);
        w->on_draw(w, cx, cy);
        gfx_reset_clip();
    }
}

void wm_draw_all(void)
{
    window_t *top = wm_focused();
    for (int i = 0; i < wm_count; i++) {
        window_t *w = wm_order[i];
        if (!w->minimized)
            draw_window(w, w == top);
    }
}
