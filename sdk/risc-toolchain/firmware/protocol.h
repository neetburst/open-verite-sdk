/* SPDX-License-Identifier: MIT */
#ifndef VERITE_OPEN_FIRMWARE_PROTOCOL_H
#define VERITE_OPEN_FIRMWARE_PROTOCOL_H

#define VUC_PCI_ENTRY 0x1fc000
#define VUC_PCI_FRAMEBUFFER 0x1fd000
#ifdef VUC_WIN95_PCI
#define VUC_ENTRY VUC_PCI_ENTRY
#define VUC_FRAMEBUFFER VUC_PCI_FRAMEBUFFER
#else
#define VUC_ENTRY 0x1000
#define VUC_FRAMEBUFFER 0x4000
#endif
#define VUC_WIDTH 64
#define VUC_HEIGHT 48
#define VUC_PITCH 128

/* Packet words are opcode, x, y, width, height, RGB565. */
#define VUC_PACKET_WORDS 6
#define VUC_HALT 0
#define VUC_CLEAR 1
#define VUC_FILL_RECT 2
#define VUC_OK 0x4f4b
#define VUC_UNKNOWN 0x4552

/* Raster commands run in FIFO order. Only SYNC produces a reply. */
#define VUC_RASTER_STATE 0x40  /* count, then pairs of pixel-register index and value */
#define VUC_RASTER_SPAN  0x41  /* X, Y, count, DrawCtl, eight initial values and eight deltas */
#define VUC_RASTER_SYNC  0x42  /* echoes the opcode after the pixel engine becomes idle */
#define VUC_RASTER_FILL  0x43  /* address, byte pitch, pixel width, height, RGB565 */
#define VUC_RASTER_LOOKUP 0x44 /* RGB565 table address, destination address, count, packed byte indices */

#endif
