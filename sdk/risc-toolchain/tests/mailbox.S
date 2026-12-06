/* SPDX-License-Identifier: MIT */
#define LOAD(reg, value) li reg, value

    .text
    .globl risc_start
risc_start:
    LOAD(r128, 19)
    LOAD(r129, 23)
    rjmp write_mailbox
    add r130, r128, r129
    halt

    .data
    .long write_mailbox
