#include "apps.h"
#include "wm.h"
#include "gfx.h"
#include "gui.h"
#include "theme.h"
#include "icons.h"
#include "string.h"
#include "pmm.h"

static window_t *st_win;

static const u32 accents[6] = {
    0x4C8CFF,    /* blue */
    0x9664F0,    /* purple */
    0x3CB46E,    /* green */
    0xF58C32,    /* orange */
    0xE65A6E,    /* red */
    0x28B4B4,    /* teal */
};

#define ROW_THEME_Y   46
#define ROW_ACCENT_Y  130
#define SW            34

static void on_draw(window_t *w, int cx, int cy)
{
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);
    gfx_fill(cx, cy, cw, ch, TH->surface);

    gfx_text(cx + 16, cy + 16, "Appearance", TH->text);

    /* theme buttons */
    const char *names[2] = { "Dark", "Light" };
    for (int i = 0; i < 2; i++) {
        int bx = cx + 16 + i * 110;
        bool on = (i == 0) == theme_is_dark();
        gfx_fill_rounded(bx, cy + ROW_THEME_Y, 100, 32, 8,
                         on ? theme_accent : TH->field);
        gfx_text(bx + (100 - gfx_text_w(names[i])) / 2, cy + ROW_THEME_Y + 8,
                 names[i], on ? RGB(255, 255, 255) : TH->text);
    }

    gfx_text(cx + 16, cy + ROW_ACCENT_Y - 28, "Accent color", TH->text);
    for (int i = 0; i < 6; i++) {
        int bx = cx + 16 + i * (SW + 12);
        gfx_fill_rounded(bx, cy + ROW_ACCENT_Y, SW, SW, 10, accents[i]);
        if (accents[i] == theme_accent)
            gfx_rect(bx - 2, cy + ROW_ACCENT_Y - 2, SW + 4, SW + 4, TH->text);
    }

    char buf[80];
    gfx_text(cx + 16, cy + ROW_ACCENT_Y + 60, "Display", TH->text);
    ksprintf(buf, "%d x %d x 32  (pick a different mode at the boot menu)",
             gfx_w(), gfx_h());
    gfx_text(cx + 16, cy + ROW_ACCENT_Y + 84, buf, TH->text_dim);

    gfx_text(cx + 16, cy + ROW_ACCENT_Y + 124, "About", TH->text);
    gfx_text(cx + 16, cy + ROW_ACCENT_Y + 148,
             "Glass 67 (2.0) -- built entirely from scratch", TH->text_dim);
    ksprintf(buf, "i386 protected mode, %u MiB RAM, ramfs, COM1 mirror",
             (u32)(pmm_ram_bytes() / (1024 * 1024)));
    gfx_text(cx + 16, cy + ROW_ACCENT_Y + 168, buf, TH->text_dim);
}

static void on_mouse(window_t *w, int mx, int my, int ev)
{
    UNUSED(w);
    if (ev != M_DOWN)
        return;

    for (int i = 0; i < 2; i++) {
        int bx = 16 + i * 110;
        if (mx >= bx && mx < bx + 100 &&
            my >= ROW_THEME_Y && my < ROW_THEME_Y + 32) {
            theme_set_dark(i == 0);
            gui_theme_changed();
            return;
        }
    }
    for (int i = 0; i < 6; i++) {
        int bx = 16 + i * (SW + 12);
        if (mx >= bx && mx < bx + SW &&
            my >= ROW_ACCENT_Y && my < ROW_ACCENT_Y + SW) {
            theme_set_accent(accents[i]);
            gui_theme_changed();
            return;
        }
    }
}

static void on_close(window_t *w)
{
    UNUSED(w);
    st_win = NULL;
}

void app_settings(void)
{
    if (st_win) {
        wm_focus(st_win);
        return;
    }
    window_t *w = wm_create("Settings", ICON_SETTINGS, 520, 420);
    if (!w)
        return;
    w->on_draw = on_draw;
    w->on_mouse = on_mouse;
    w->on_close = on_close;
    st_win = w;
}
