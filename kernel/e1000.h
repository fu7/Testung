#pragma once
#include "common.h"

bool e1000_init(void);
const u8 *e1000_mac(void);
int  e1000_send(const void *frame, u32 len);            /* 0 ok */
int  e1000_recv(void *buf, u32 cap);                    /* bytes or 0 */
