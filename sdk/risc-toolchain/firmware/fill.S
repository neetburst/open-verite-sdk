/* SPDX-License-Identifier: MIT */
#include "protocol.h"

    .text
    .globl verite_fill_rect
    .align 4
verite_fill_rect:
    /* Reject origins outside the surface before computing remaining space. */
    sltui r156, r141, VUC_WIDTH
    sltui r157, r142, VUC_HEIGHT
    and r156, r156, r157
    bez r156, done
    li r152, VUC_WIDTH
    sub r152, r152, r141
    sltu r156, r152, r143
    bez r156, width_ready
    nop
    or r143, r152, r0
width_ready:
    li r152, VUC_HEIGHT
    sub r152, r152, r142
    sltu r156, r152, r144
    bez r156, height_ready
    nop
    or r144, r152, r0
height_ready:
    bez r143, done
    nop
    bez r144, done
    nop

    /* FILL takes the address and pixel count from the r160/r161 pair. */
    li r128, 2
    or r129, r13, r0
    and r145, r145, r9
    sli r130, r145, 16
    or r130, r130, r145
    muli r160, r142, VUC_PITCH
    sli r152, r141, 1
    add r160, r160, r152
    add r160, r160, r150
    or r161, r143, r0
    li r176, VUC_PITCH

row:
    fill r166, r160, r176
    subi r144, r144, 1
    bnez r144, row
    or r160, r166, r0

    /* The final scanline can still be active when the RISC reaches here. */
wait:
    andi r156, r37, 2
    bnez r156, wait
    nop
done:
    jmprl r0, ra
    nop
