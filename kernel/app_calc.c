#include "apps.h"
#include "wm.h"
#include "icons.h"
#include "gfx.h"
#include "theme.h"
#include "string.h"
#include "heap.h"
#include "console.h"

#define EXPR_MAX 48

typedef struct {
    char expr[EXPR_MAX];
    char shown[EXPR_MAX];
    bool error;
} calc_t;

static window_t *calc_win;

/* ---- tiny recursive-descent integer expression parser ---- */

static const char *pp;
static bool perr;

static i32 parse_expr(void);

static i32 parse_factor(void)
{
    while (*pp == ' ') pp++;
    if (*pp == '-') {
        pp++;
        return -parse_factor();
    }
    if (*pp == '(') {
        pp++;
        i32 v = parse_expr();
        if (*pp == ')')
            pp++;
        else
            perr = true;
        return v;
    }
    if (*pp < '0' || *pp > '9') {
        perr = true;
        return 0;
    }
    i32 v = 0;
    while (*pp >= '0' && *pp <= '9')
        v = v * 10 + (*pp++ - '0');
    return v;
}

static i32 parse_term(void)
{
    i32 v = parse_factor();
    for (;;) {
        while (*pp == ' ') pp++;
        if (*pp == '*') {
            pp++;
            v *= parse_factor();
        } else if (*pp == '/') {
            pp++;
            i32 d = parse_factor();
            if (d == 0) { perr = true; return 0; }
            v /= d;
        } else if (*pp == '%') {
            pp++;
            i32 d = parse_factor();
            if (d == 0) { perr = true; return 0; }
            v %= d;
        } else {
            return v;
        }
    }
}

static i32 parse_expr(void)
{
    i32 v = parse_term();
    for (;;) {
        while (*pp == ' ') pp++;
        if (*pp == '+') {
            pp++;
            v += parse_term();
        } else if (*pp == '-') {
            pp++;
            v -= parse_term();
        } else {
            return v;
        }
    }
}

static void calc_eval(calc_t *c)
{
    pp = c->expr;
    perr = false;
    i32 v = parse_expr();
    if (perr || *pp) {
        strcpy(c->shown, "Error");
        c->error = true;
    } else {
        ksprintf(c->expr, "%d", v);
        strcpy(c->shown, c->expr);
        c->error = false;
    }
}

static void calc_input(calc_t *c, char ch)
{
    if (c->error) {
        c->expr[0] = 0;
        c->error = false;
    }
    if (ch == 'C') {
        c->expr[0] = 0;
    } else if (ch == '<') {
        int n = strlen(c->expr);
        if (n)
            c->expr[n - 1] = 0;
    } else if (ch == '=') {
        if (c->expr[0])
            calc_eval(c);
        strcpy(c->shown, c->expr);
        return;
    } else {
        int n = strlen(c->expr);
        if (n < EXPR_MAX - 2) {
            c->expr[n] = ch;
            c->expr[n + 1] = 0;
        }
    }
    strcpy(c->shown, c->expr);
}

/* ---- UI ---- */

static const char keys[5][4] = {
    { 'C', '(', ')', '/' },
    { '7', '8', '9', '*' },
    { '4', '5', '6', '-' },
    { '1', '2', '3', '+' },
    { '0', '%', '<', '=' },
};

#define BTN_W2 56
#define BTN_H2 44
#define GAP    8

static void on_draw(window_t *w, int cx, int cy)
{
    calc_t *c = w->data;
    int x0, y0, cw, ch;
    wm_content_rect(w, &x0, &y0, &cw, &ch);
    gfx_fill(cx, cy, cw, ch, TH->surface);

    /* display */
    gfx_fill_rounded(cx + GAP, cy + GAP, cw - 2 * GAP, 48, 8, TH->field);
    const char *s = c->shown[0] ? c->shown : "0";
    int tw = gfx_text_w(s);
    if (tw < cw - 4 * GAP)
        gfx_text2(cx + cw - GAP - 12 - tw * 2 > 0 ?
                  cx + cw - GAP - 12 - tw * 2 : cx + GAP + 6,
                  cy + GAP + 8, s, c->error ? RGB(230, 90, 90) : TH->text);
    else
        gfx_text(cx + GAP + 8, cy + GAP + 16, s, TH->text);

    for (int r = 0; r < 5; r++)
        for (int col = 0; col < 4; col++) {
            int bx = cx + GAP + col * (BTN_W2 + GAP);
            int by = cy + 66 + r * (BTN_H2 + GAP);
            char k = keys[r][col];
            u32 bg = TH->field;
            u32 fg = TH->text;
            if (k == '=') { bg = theme_accent; fg = RGB(255, 255, 255); }
            else if (k == 'C') { bg = TH->close_hover; fg = RGB(255, 255, 255); }
            gfx_fill_rounded(bx, by, BTN_W2, BTN_H2, 8, bg);
            char lab[2] = { k == '<' ? 'B' : k, 0 };
            if (k == '<') {
                gfx_text(bx + BTN_W2 / 2 - 8, by + BTN_H2 / 2 - 8, "<-", fg);
            } else {
                gfx_text(bx + BTN_W2 / 2 - 4, by + BTN_H2 / 2 - 8, lab, fg);
            }
        }
}

static void on_mouse(window_t *w, int mx, int my, int ev)
{
    if (ev != M_DOWN)
        return;
    calc_t *c = w->data;
    for (int r = 0; r < 5; r++)
        for (int col = 0; col < 4; col++) {
            int bx = GAP + col * (BTN_W2 + GAP);
            int by = 66 + r * (BTN_H2 + GAP);
            if (mx >= bx && mx < bx + BTN_W2 && my >= by && my < by + BTN_H2)
                calc_input(c, keys[r][col]);
        }
}

static void on_key(window_t *w, int key)
{
    calc_t *c = w->data;
    if ((key >= '0' && key <= '9') || key == '+' || key == '-' ||
        key == '*' || key == '/' || key == '%' || key == '(' || key == ')')
        calc_input(c, (char)key);
    else if (key == '\n' || key == '=')
        calc_input(c, '=');
    else if (key == '\b')
        calc_input(c, '<');
    else if (key == 27)
        calc_input(c, 'C');
}

static void on_close(window_t *w)
{
    kfree(w->data);
    calc_win = NULL;
}

void app_calc(void)
{
    if (calc_win) {
        wm_focus(calc_win);
        return;
    }
    window_t *w = wm_create("Calculator", ICON_CALC, 280, 380);
    if (!w)
        return;
    w->resizable = false;
    calc_t *c = kmalloc(sizeof(calc_t));
    memset(c, 0, sizeof(*c));
    w->data = c;
    w->on_draw = on_draw;
    w->on_mouse = on_mouse;
    w->on_key = on_key;
    w->on_close = on_close;
    calc_win = w;
}
