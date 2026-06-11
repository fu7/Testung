#include "icons.h"
#include "gfx.h"
#include "theme.h"

const char *icon_names[ICON_COUNT] = {
    "Terminal", "Files", "Notepad", "Paint", "Monitor", "Settings",
};

/* Procedural app icons, drawn into a size x size box. */
void icon_draw(int id, int x, int y, int s)
{
    int r = s / 6;

    switch (id) {
    case ICON_TERMINAL:
        gfx_fill_rounded(x, y, s, s, r, RGB(18, 20, 26));
        gfx_rect(x, y, s, s, RGB(80, 84, 96));
        /* "> " prompt */
        gfx_fill(x + s / 5,             y + s / 3,         s / 8, s / 12, RGB(120, 230, 140));
        gfx_fill(x + s / 5 + s / 16,    y + s / 3 + s / 12, s / 8, s / 12, RGB(120, 230, 140));
        gfx_fill(x + s / 5,             y + s / 3 + s / 6,  s / 8, s / 12, RGB(120, 230, 140));
        gfx_fill(x + s / 2,             y + s / 3 + s / 6,  s / 3, s / 12, RGB(220, 224, 232));
        break;

    case ICON_EXPLORER:
        /* folder */
        gfx_fill_rounded(x, y + s / 4, s, (3 * s) / 4, r, RGB(250, 200, 80));
        gfx_fill_rounded(x, y + s / 8, s / 2, s / 3, r / 2, RGB(255, 220, 120));
        gfx_fill_rounded(x, y + s / 3, s, (2 * s) / 3, r, RGB(255, 214, 100));
        break;

    case ICON_NOTEPAD:
        gfx_fill_rounded(x + s / 8, y, (3 * s) / 4, s, r / 2, RGB(245, 246, 250));
        for (int i = 0; i < 4; i++)
            gfx_fill(x + s / 4, y + s / 5 + i * (s / 6), s / 2, 2, RGB(140, 150, 170));
        gfx_fill(x + s / 4, y + s / 5 + 4 * (s / 6), s / 3, 2, RGB(140, 150, 170));
        break;

    case ICON_PAINT: {
        /* palette: colored dots on a rounded board */
        gfx_fill_rounded(x, y + s / 10, s, (4 * s) / 5, s / 3, RGB(222, 184, 135));
        int d = s / 5;
        gfx_fill_rounded(x + s / 6,     y + s / 4,     d, d, d / 2, RGB(220, 60, 60));
        gfx_fill_rounded(x + s / 2,     y + s / 5,     d, d, d / 2, RGB(60, 120, 230));
        gfx_fill_rounded(x + s / 4,     y + s / 2,     d, d, d / 2, RGB(70, 190, 90));
        gfx_fill_rounded(x + (3*s)/5,   y + s / 2,     d, d, d / 2, RGB(245, 210, 70));
        break;
    }

    case ICON_SYSMON: {
        gfx_fill_rounded(x, y, s, s, r, RGB(20, 30, 44));
        gfx_rect(x, y, s, s, RGB(80, 90, 110));
        int bw = s / 6;
        gfx_fill(x + bw,         y + s / 2,       bw, (2 * s) / 5, RGB(90, 200, 250));
        gfx_fill(x + bw * 5 / 2, y + s / 3,       bw, (3 * s) / 5 - s / 14, RGB(120, 230, 140));
        gfx_fill(x + bw * 4,     y + (3 * s) / 5, bw, s / 4, RGB(250, 200, 80));
        break;
    }

    case ICON_SETTINGS: {
        /* gear: ring + teeth */
        u32 c = TH->dark ? RGB(200, 205, 215) : RGB(90, 95, 110);
        int cx = x + s / 2, cy = y + s / 2;
        int ro = s / 2 - 1, ri = s / 5;
        for (int j = -ro; j <= ro; j++)
            for (int i = -ro; i <= ro; i++) {
                int d2 = i * i + j * j;
                if (d2 <= ro * ro && d2 >= ri * ri) {
                    /* teeth: keep only 8 angular sectors near the rim */
                    if (d2 > (ro - s / 6) * (ro - s / 6)) {
                        int ax = i > 0 ? i : -i, ay = j > 0 ? j : -j;
                        bool spoke = (ax < s / 8) || (ay < s / 8) ||
                                     (ax - ay < s / 8 && ay - ax < s / 8);
                        if (!spoke)
                            continue;
                    }
                    gfx_pixel(cx + i, cy + j, c);
                }
            }
        break;
    }
    }
}
