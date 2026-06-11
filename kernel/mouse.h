#pragma once
#include "common.h"

typedef struct {
    i16 x, y;
    u8 buttons;        /* bit0 = left, bit1 = right, bit2 = middle */
    i8 wheel;          /* scroll: positive = down */
} mouse_event_t;

void mouse_init(int screen_w, int screen_h);
bool mouse_poll(mouse_event_t *ev);   /* false if queue empty */
int  mouse_x(void);
int  mouse_y(void);
