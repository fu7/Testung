#pragma once
#include "common.h"

#define TITLE_H 34
#define WM_MAX  10

/* content-relative mouse event types */
#define M_MOVE  0
#define M_DOWN  1
#define M_UP    2
#define M_DRAG  3
#define M_WHEEL 4                      /* delta in wm_wheel */

typedef struct window window_t;
struct window {
    bool used;
    bool minimized;
    bool resizable;
    int x, y, w, h;                /* outer frame (title bar included) */
    int min_w, min_h;
    char title[48];
    int icon;
    void *data;
    void (*on_draw)(window_t *, int cx, int cy);
    void (*on_mouse)(window_t *, int mx, int my, int ev);
    void (*on_key)(window_t *, int key);
    void (*on_close)(window_t *);
    void (*on_resize)(window_t *);
    bool (*on_tick)(window_t *);   /* called every ~10ms; return true to redraw */
};

extern int wm_wheel;                   /* wheel delta for M_WHEEL events */

extern window_t *wm_order[WM_MAX];     /* bottom .. top */
extern int wm_count;

/* hover state, set each frame by the GUI before drawing */
extern window_t *wm_hover_win;
extern int wm_hover_btn;               /* 0 none, 1 close, 2 minimize */

window_t *wm_create(const char *title, int icon, int w, int h);
void      wm_close(window_t *win);
void      wm_focus(window_t *win);
window_t *wm_focused(void);            /* topmost non-minimized window */
window_t *wm_find_icon(int icon);

window_t *wm_window_at(int x, int y);  /* topmost visible window at point */
bool      wm_in_titlebar(window_t *w, int x, int y);
int       wm_titlebar_button(window_t *w, int x, int y);
void      wm_content_rect(window_t *w, int *cx, int *cy, int *cw, int *ch);

void      wm_draw_all(void);
