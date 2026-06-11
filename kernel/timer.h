#pragma once
#include "common.h"

#define TIMER_HZ 100

void timer_init(void);
u32  timer_ticks(void);
u32  timer_uptime_seconds(void);
void sleep_ms(u32 ms);
void beep(u32 freq_hz, u32 ms);
