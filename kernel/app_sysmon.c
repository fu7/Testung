#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "theme.h"
#include "icons.h"
#include "string.h"
#include "heap.h"
#include "pmm.h"
#include "timer.h"

#define HIST 120

static window_t *sm_win;
static u8 hist[HIST];
static int hist_n;

void sysmon_second(void)
{
    if (!sm_win)
        return;
    u8 pct = (u8)((heap_used_bytes() >> 10) * 100 / (heap_total_bytes() >> 10));
    if (hist_n == HIST) {
        memmove(hist, hist + 1, HIST - 1);
        hist_n--;
    }
    hist[hist_n++] = pct;
}

static void bar(int x, int y, int w, u32 frac_num, u32 frac_den, u32 color)
{
    gfx_fill_rounded(x, y, w, 14, 7, TH->field);
    /* scale down to keep w * num inside 32 bits (values are byte counts) */
    u32 num = frac_num >> 12, den = frac_den >> 12;
    int fill = den ? (int)((u32)w * num / den) : 0;
    if (fill > 6)
        gfx_fill_rounded(x, y, fill, 14, 7, color);
}

static void on_draw(window_t *w, int cx, int cy)
{
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);
    gfx_fill(cx, cy, cw, ch, TH->surface);

    char buf[96];
    int y = cy + 14;
    u32 s = timer_uptime_seconds();

    ksprintf(buf, "Uptime  %d:%02d:%02d        Timer  %u ticks @ 100 Hz",
             (int)(s / 3600), (int)((s / 60) % 60), (int)(s % 60), timer_ticks());
    gfx_text(cx + 16, y, buf, TH->text);
    y += 30;

    ksprintf(buf, "Physical memory   %u / %u MiB",
             pmm_used_bytes() / (1024 * 1024), pmm_total_bytes() / (1024 * 1024));
    gfx_text(cx + 16, y, buf, TH->text);
    bar(cx + 16, y + 20, cw - 32, pmm_used_bytes(), pmm_total_bytes(),
        RGB(90, 200, 250));
    y += 50;

    ksprintf(buf, "Kernel heap   %u / %u KiB",
             heap_used_bytes() / 1024, heap_total_bytes() / 1024);
    gfx_text(cx + 16, y, buf, TH->text);
    bar(cx + 16, y + 20, cw - 32, heap_used_bytes(), heap_total_bytes(),
        RGB(120, 230, 140));
    y += 50;

    ksprintf(buf, "Open windows  %d", wm_count);
    gfx_text(cx + 16, y, buf, TH->text);
    y += 28;

    /* heap usage sparkline */
    gfx_text(cx + 16, y, "Heap usage (last 2 min)", TH->text_dim);
    int gy = y + 22, gh = ch - (gy - cy) - 14;
    if (gh > 20) {
        gfx_fill_rounded(cx + 16, gy, cw - 32, gh, 6, TH->field);
        int gw = cw - 40;
        int bw2 = gw / HIST > 2 ? gw / HIST : 2;
        for (int i = 0; i < hist_n; i++) {
            int bh = hist[i] * (gh - 8) / 100;
            if (bh < 2)
                bh = 2;
            gfx_fill(cx + 20 + i * bw2, gy + gh - 4 - bh, bw2 - 1, bh,
                     theme_accent);
        }
    }
}

static void on_close(window_t *w)
{
    UNUSED(w);
    sm_win = NULL;
}

void app_sysmon(void)
{
    if (sm_win) {
        wm_focus(sm_win);
        return;
    }
    window_t *w = wm_create("System Monitor", ICON_SYSMON, 480, 400);
    if (!w)
        return;
    w->on_draw = on_draw;
    w->on_close = on_close;
    sm_win = w;
    hist_n = 0;
    sysmon_second();
}
