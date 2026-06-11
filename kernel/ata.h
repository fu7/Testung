#pragma once
#include "common.h"

bool ata_init(void);                /* identify primary master */
u32  ata_sectors(void);             /* LBA28 capacity */
int  ata_read(u32 lba, u32 count, void *buf);          /* 0 ok */
int  ata_write(u32 lba, u32 count, const void *buf);   /* 0 ok */
