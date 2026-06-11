#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "string.h"
#include "heap.h"
#include "pmm.h"
#include "timer.h"
#include "task.h"

#define ROW_H 30
#define HDR_H 34

static window_t *tm_win;

static void on_draw(window_t *w, int cx, int cy)
{
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);
    gfx_fill(cx, cy, cw, ch, TH->surface);

    char buf[96];
    gfx_text(cx + 12, cy + 10, "Windows", TH->text);
    ksprintf(buf, "%d open", wm_count);
    gfx_text(cx + cw - 12 - gfx_text_w(buf), cy + 10, buf, TH->text_dim);

    int win_rows = wm_count < 6 ? wm_count : 6;
    for (int i = 0; i < win_rows; i++) {
        window_t *t = wm_order[wm_count - 1 - i];   /* topmost first */
        int ry = cy + HDR_H + i * ROW_H;
        if (ry + ROW_H > cy + ch - 50)
            break;
        gfx_fill_rounded(cx + 8, ry, cw - 16, ROW_H - 4, 6, TH->field);
        icon_draw(t->icon, cx + 16, ry + 4, 18);
        gfx_text(cx + 44, ry + 5, t->title, TH->text);
        ksprintf(buf, "%dx%d%s", t->w, t->h, t->minimized ? "  (min)" : "");
        gfx_text(cx + cw - 110 - gfx_text_w(buf), ry + 5, buf, TH->text_dim);
        /* end button */
        gfx_fill_rounded(cx + cw - 64, ry + 3, 48, ROW_H - 10, 6,
                         TH->close_hover);
        gfx_text(cx + cw - 64 + (48 - gfx_text_w("End")) / 2, ry + 6, "End",
                 RGB(255, 255, 255));
    }

    /* tasks section */
    static const char *states[] = { "ready", "sleeping", "zombie" };
    int ty = cy + HDR_H + win_rows * ROW_H + 10;
    gfx_text(cx + 12, ty, "Tasks (kernel scheduler)", TH->text);
    ty += 24;
    int tn = task_count();
    for (int i = 0; i < tn && ty + 22 < cy + ch - 30; i++) {
        task_t *t = task_at(i);
        if (!t)
            break;
        ksprintf(buf, "%d", t->id);
        gfx_text(cx + 16, ty, buf, TH->text_dim);
        gfx_text(cx + 48, ty, t->name, TH->text);
        gfx_text(cx + 210, ty, states[t->state], TH->text_dim);
        if (t->user)
            gfx_text(cx + 300, ty, "ring3", theme_accent);
        ksprintf(buf, "%u ticks", t->ticks_run);
        gfx_text(cx + cw - 16 - gfx_text_w(buf), ty, buf, TH->text_dim);
        ty += 22;
    }

    u32 s = timer_uptime_seconds();
    ksprintf(buf, "Heap %u/%u KiB    RAM %u/%u MiB    up %d:%02d:%02d",
             heap_used_bytes() / 1024, heap_total_bytes() / 1024,
             pmm_used_bytes() / (1024 * 1024), pmm_total_bytes() / (1024 * 1024),
             (int)(s / 3600), (int)((s / 60) % 60), (int)(s % 60));
    gfx_text(cx + 12, cy + ch - 24, buf, TH->text_dim);
}

static void on_mouse(window_t *w, int mx, int my, int ev)
{
    if (ev != M_DOWN)
        return;
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    UNUSED(cx); UNUSED(cy); UNUSED(ch);

    int i = (my - HDR_H) / ROW_H;
    if (my < HDR_H || i < 0 || i >= wm_count)
        return;
    if (mx >= cw - 64 && mx < cw - 16) {
        window_t *t = wm_order[wm_count - 1 - i];
        wm_close(t);                      /* may close ourselves; that's fine */
    }
}

static void on_close(window_t *w)
{
    UNUSED(w);
    tm_win = NULL;
}

void app_taskmgr(void)
{
    if (tm_win) {
        wm_focus(tm_win);
        return;
    }
    window_t *w = wm_create("Task Manager", ICON_TASKMGR, 520, 420);
    if (!w)
        return;
    w->on_draw = on_draw;
    w->on_mouse = on_mouse;
    w->on_close = on_close;
    tm_win = w;
}
