#pragma once
#include "common.h"

void pci_scan(void);   /* print all devices on buses 0-7 */

typedef struct {
    u8 bus, dev, fn;
    u32 bar[2];
} pci_dev_t;

bool pci_find_device(u16 vendor, u16 device, pci_dev_t *out);
void pci_enable_master(const pci_dev_t *d);   /* bus master + io + mem */
