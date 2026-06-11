#pragma once
#include "common.h"

typedef struct {
    u8 second, minute, hour, day, month;
    u16 year;
} rtc_time_t;

rtc_time_t rtc_read(void);
