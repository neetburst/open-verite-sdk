/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_WIN95_PCI_H
#define OPENRREDLINE_WIN95_PCI_H

#include "../../risc-toolchain/firmware/protocol.h"

#define OVPCI_QUERY 1
#define OVPCI_ACQUIRE 2
#define OVPCI_UPLOAD 3
#define OVPCI_DOWNLOAD 4
#define OVPCI_START 5
#define OVPCI_SEND 6
#define OVPCI_RECEIVE 7
#define OVPCI_V1000 0x00011163UL
#define OVPCI_V2X00 0x20001163UL

/* Native buffers and relocated firmware live above the legacy VGA aperture. */
#define OVPCI_VRAM_FIRST 0x40000UL
#define OVPCI_FIRMWARE_BASE VUC_PCI_ENTRY
#define OVPCI_VRAM_LIMIT 0x200000UL

struct ovpci_device {
    unsigned long id, bdf, command, local_bar, io_bar, mmio_bar;
    unsigned long mode;
};

struct ovpci_memory {
    unsigned long address, pixel_bytes;
};

#endif
