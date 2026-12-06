/* SPDX-License-Identifier: MIT */
    .text
    .globl write_mailbox
write_mailbox:
    li r131, 0x100
    sw 0(r131), r130
    halt
