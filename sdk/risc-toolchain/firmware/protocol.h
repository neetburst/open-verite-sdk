/* SPDX-License-Identifier: MIT */
#ifndef VERITE_OPEN_FIRMWARE_PROTOCOL_H
#define VERITE_OPEN_FIRMWARE_PROTOCOL_H

#define VUC_ENTRY 0x1000
#define VUC_FRAMEBUFFER 0x4000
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

#endif
