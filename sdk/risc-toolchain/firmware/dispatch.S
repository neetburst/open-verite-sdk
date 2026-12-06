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
