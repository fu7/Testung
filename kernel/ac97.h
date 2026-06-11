#pragma once
#include "common.h"

bool ac97_init(void);
bool ac97_present(void);
int  ac97_tone(u32 freq_hz, u32 ms);    /* square wave through the DAC */
