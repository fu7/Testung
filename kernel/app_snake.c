#include "apps.h"
#include "wm.h"
#include "icons.h"
#include "gfx.h"
#include "theme.h"
#include "string.h"
#include "heap.h"
#include "timer.h"
#include "rtc.h"
#include "console.h"
#include "notify.h"

#define CELL   16
#define COLS   24
#define ROWS   18
#define MAXLEN (COLS * ROWS)
#define BAR_H  28

typedef struct {
    u8 sx[MAXLEN], sy[MAXLEN];
    int len;
    int dir, next_dir;                 /* 0 up, 1 right, 2 down, 3 left */
    int fx, fy;
    int score, best;
    bool alive;
    u32 last_move;
    u32 rng;
} snake_t;

static window_t *snake_win;

static u32 rnd(snake_t *s)
{
    s->rng ^= s->rng << 13;
    s->rng ^= s->rng >> 17;
    s->rng ^= s->rng << 5;
    return s->rng;
}

static void place_food(snake_t *s)
{
    for (;;) {
        int x = rnd(s) % COLS, y = rnd(s) % ROWS;
        bool hit = false;
        for (int i = 0; i < s->len; i++)
            if (s->sx[i] == x && s->sy[i] == y)
                hit = true;
        if (!hit) {
            s->fx = x;
            s->fy = y;
            return;
        }
    }
}

static void snake_reset(snake_t *s)
{
    s->len = 4;
    for (int i = 0; i < s->len; i++) {
        s->sx[i] = COLS / 2 - i;
        s->sy[i] = ROWS / 2;
    }
    s->dir = s->next_dir = 1;
    s->score = 0;
    s->alive = true;
    s->last_move = timer_ticks();
    place_food(s);
}

static bool on_tick(window_t *w)
{
    snake_t *s = w->data;
    if (!s->alive || w->minimized)
        return false;
    int speed = 12 - s->score / 4;
    if (speed < 5)
        speed = 5;
    if (timer_ticks() - s->last_move < (u32)speed)
        return false;
    s->last_move = timer_ticks();

    s->dir = s->next_dir;
    int hx = s->sx[0], hy = s->sy[0];
    switch (s->dir) {
    case 0: hy--; break;
    case 1: hx++; break;
    case 2: hy++; break;
    case 3: hx--; break;
    }

    bool dead = hx < 0 || hx >= COLS || hy < 0 || hy >= ROWS;
    for (int i = 0; i < s->len - 1 && !dead; i++)
        if (s->sx[i] == hx && s->sy[i] == hy)
            dead = true;
    if (dead) {
        s->alive = false;
        if (s->score > s->best)
            s->best = s->score;
        char msg[48];
        ksprintf(msg, "Game over - score %d", s->score);
        notify("Snake", msg);
        return true;
    }

    bool grow = (hx == s->fx && hy == s->fy);
    int newlen = grow && s->len < MAXLEN ? s->len + 1 : s->len;
    memmove(&s->sx[1], &s->sx[0], (newlen - 1));
    memmove(&s->sy[1], &s->sy[0], (newlen - 1));
    s->sx[0] = hx;
    s->sy[0] = hy;
    s->len = newlen;
    if (grow) {
        s->score++;
        place_food(s);
    }
    return true;
}

static void on_draw(window_t *w, int cx, int cy)
{
    snake_t *s = w->data;
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);

    gfx_fill(cx, cy, cw, ch, RGB(16, 26, 18));
    char buf[64];
    ksprintf(buf, "Score %d   Best %d   (arrows to steer, R to restart)",
             s->score, s->best);
    gfx_text(cx + 8, cy + 6, buf, RGB(180, 220, 185));

    int gx = cx + (cw - COLS * CELL) / 2;
    int gy = cy + BAR_H;
    gfx_fill_rounded(gx - 3, gy - 3, COLS * CELL + 6, ROWS * CELL + 6, 6,
                     RGB(22, 36, 25));
    gfx_rect(gx - 3, gy - 3, COLS * CELL + 6, ROWS * CELL + 6, RGB(60, 100, 68));

    gfx_fill_rounded(gx + s->fx * CELL + 2, gy + s->fy * CELL + 2,
                     CELL - 4, CELL - 4, 5, RGB(230, 80, 80));

    for (int i = s->len - 1; i >= 0; i--) {
        u32 c = i == 0 ? RGB(150, 250, 150)
                       : gfx_mix(RGB(70, 190, 80), RGB(40, 120, 50),
                                 (u8)(255 - i * 200 / (s->len ? s->len : 1)));
        gfx_fill_rounded(gx + s->sx[i] * CELL + 1, gy + s->sy[i] * CELL + 1,
                         CELL - 2, CELL - 2, 4, c);
    }

    if (!s->alive) {
        gfx_blend(gx, gy, COLS * CELL, ROWS * CELL, RGB(0, 0, 0), 140);
        gfx_text2(gx + COLS * CELL / 2 - 9 * 8, gy + ROWS * CELL / 2 - 24,
                  "GAME OVER", RGB(255, 120, 120));
        gfx_text(gx + COLS * CELL / 2 - 11 * 4, gy + ROWS * CELL / 2 + 16,
                 "press R to restart", RGB(230, 230, 230));
    }
}

static void on_key(window_t *w, int key)
{
    snake_t *s = w->data;
    switch (key) {
    case KEY_UP:    if (s->dir != 2) s->next_dir = 0; break;
    case KEY_RIGHT: if (s->dir != 3) s->next_dir = 1; break;
    case KEY_DOWN:  if (s->dir != 0) s->next_dir = 2; break;
    case KEY_LEFT:  if (s->dir != 1) s->next_dir = 3; break;
    case 'r': case 'R': case '\n':
        if (!s->alive)
            snake_reset(s);
        break;
    }
}

static void on_close(window_t *w)
{
    kfree(w->data);
    snake_win = NULL;
}

void app_snake(void)
{
    if (snake_win) {
        wm_focus(snake_win);
        return;
    }
    window_t *w = wm_create("Snake", ICON_SNAKE,
                            COLS * CELL + 26, ROWS * CELL + BAR_H + 48);
    if (!w)
        return;
    w->resizable = false;
    snake_t *s = kmalloc(sizeof(snake_t));
    memset(s, 0, sizeof(*s));
    rtc_time_t t = rtc_read();
    s->rng = timer_ticks() ^ (t.second * 977u) ^ 0x9E3779B9u;
    if (!s->rng)
        s->rng = 1;
    snake_reset(s);
    w->data = s;
    w->on_draw = on_draw;
    w->on_key = on_key;
    w->on_tick = on_tick;
    w->on_close = on_close;
    snake_win = w;
}
