#pragma once
#include "common.h"

void gdt_init(void);
void tss_set_esp0(u32 esp0);
