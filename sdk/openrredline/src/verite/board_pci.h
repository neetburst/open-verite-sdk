/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_BOARD_PCI_H
#define OPENRREDLINE_BOARD_PCI_H

#include "../../win95/pci.h"
#include <windows.h>

HANDLE rr_pci_open(const char *driver);
int rr_pci_query(HANDLE driver, struct ovpci_device *device);
int rr_pci_start(HANDLE driver, const unsigned char *image, DWORD size);
int rr_pci_send(HANDLE driver, const DWORD *words, DWORD count);
int rr_pci_sync(HANDLE driver);
int rr_pci_read(HANDLE driver, DWORD address, void *data, DWORD size, DWORD pixel_bytes);
int rr_pci_write(HANDLE driver, DWORD address, const void *data, DWORD size, DWORD pixel_bytes);

#endif
