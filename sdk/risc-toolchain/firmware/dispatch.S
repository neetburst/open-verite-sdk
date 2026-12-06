/* SPDX-License-Identifier: MIT */
#include "protocol.h"

    .section .text.boot,"ax"
    .globl verite_start
    .align 4
verite_start:
    lui r150, %hi(verite_framebuffer)
    li r151, %lo(verite_framebuffer)
    or r150, r150, r151

/* r33 consumes an input word on read and writes a reply on store. */
read_packet:
    or r140, r33, r0
    seqi r146, r140, VUC_RASTER_STATE
    bnez r146, raster_state
    seqi r146, r140, VUC_RASTER_SPAN
    bnez r146, raster_span
    seqi r146, r140, VUC_RASTER_SYNC
    bnez r146, raster_sync
    seqi r146, r140, VUC_RASTER_FILL
    bnez r146, raster_fill
    seqi r146, r140, VUC_RASTER_LOOKUP
    bnez r146, raster_lookup
    nop
    or r141, r33, r0
    or r142, r33, r0
    or r143, r33, r0
    or r144, r33, r0
    or r145, r33, r0

    bez r140, stop
    nop
    seqi r146, r140, VUC_CLEAR
    bnez r146, clear
    seqi r146, r140, VUC_FILL_RECT
    bnez r146, draw
    nop
    rjmp read_packet
    li r33, VUC_UNKNOWN

clear:
    li r141, 0
    li r142, 0
    li r143, VUC_WIDTH
    li r144, VUC_HEIGHT
draw:
    jmpl verite_fill_rect
    nop
    jmp read_packet
    li r33, VUC_OK

stop:
    li r33, VUC_OK
    halt

raster_sync:
    andi r146, r37, 2
    bnez r146, raster_sync
    nop
    jmp read_packet
    li r33, VUC_RASTER_SYNC

raster_state:
    or r141, r33, r0
    bez r141, read_packet
    nop
write_pixel_register:
    or r142, r33, r0
    or r143, r33, r0
    spr (r142), r143
    subi r141, r141, 1
    bnez r141, write_pixel_register
    nop
    jmp read_packet
    nop

raster_span:
    or r176, r33, r0
    or r177, r33, r0
    li r178, 0
    lui r178, 1
    or r179, r0, r0
    or r180, r33, r0
    or r181, r33, r0
    or r160, r33, r0
    or r161, r33, r0
    or r162, r33, r0
    or r163, r33, r0
    or r164, r33, r0
    or r165, r33, r0
    or r166, r33, r0
    or r167, r33, r0
    or r168, r33, r0
    or r169, r33, r0
    or r170, r33, r0
    or r171, r33, r0
    or r172, r33, r0
    or r173, r33, r0
    or r174, r33, r0
    or r175, r33, r0
    li r40, 1
    stepv.xy r0, r176, r178
    sli r180, r180, 16
    step.cnt r0, r180, r0
    andi r146, r181, 1
    bez r146, span_launch
    nop
    step.q r0, r160, r0
    add r160, r160, r168
span_launch:
    or r40, r181, r0
    rdraw4 r152, r160, r168
span_wait:
    andi r146, r37, 2
    bnez r146, span_wait
    nop
    jmp read_packet
    nop

raster_fill:
    or r160, r33, r0
    or r176, r33, r0
    or r161, r33, r0
    or r144, r33, r0
    or r145, r33, r0
    li r128, 2
    or r129, r13, r0
    and r145, r145, r9
    sli r130, r145, 16
    or r130, r130, r145
    bez r144, read_packet
    nop
fill_row:
    fill r166, r160, r176
    subi r144, r144, 1
    bnez r144, fill_row
    or r160, r166, r0
fill_wait:
    andi r146, r37, 2
    bnez r146, fill_wait
    nop
    jmp read_packet
    nop

/* RISC expands byte indices using a 256-entry RGB565 table in local VRAM. */
raster_lookup:
    or r160, r33, r0
    or r161, r33, r0
    or r142, r33, r0
    bez r142, read_packet
    nop
lookup_word:
    or r143, r33, r0
    li r144, 4
lookup_pixel:
    andi r145, r143, 255
    sli r145, r145, 1
    add r145, r160, r145
    lh r146, 0(r145)
    sri r143, r143, 8
    subi r142, r142, 1
    sh 0(r161), r146
    bez r142, read_packet
    addi r161, r161, 2
    subi r144, r144, 1
    bnez r144, lookup_pixel
    nop
    jmp lookup_word
    nop
