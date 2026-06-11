#pragma once
#include "common.h"

/* Persistent storage: the /disk subtree is serialized to a reserved
   region of the boot disk (sector 2048+, 16 MiB) and reloaded at boot. */

void disk_init(void);       /* detect drive, mount /disk, load contents */
void disk_sync(void);       /* write /disk back if it changed */
bool disk_present(void);
u32  disk_capacity(void);   /* bytes reserved for /disk */
