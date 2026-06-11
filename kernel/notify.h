#pragma once
#include "common.h"

#define NOTIFY_MAX 8

typedef struct {
    char title[40];
    char text[80];
    u32 tick;
    bool seen;
} notification_t;

void notify(const char *title, const char *text);
int  notify_count(void);
const notification_t *notify_get(int i);   /* newest first */
void notify_clear(void);
u32  notify_last_tick(void);               /* tick of the newest toast */
