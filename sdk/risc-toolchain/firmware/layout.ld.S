/* SPDX-License-Identifier: MIT */
#include "protocol.h"

OUTPUT_FORMAT("elf32-verite")
OUTPUT_ARCH(verite)
ENTRY(verite_start)

MEMORY
{
    firmware (RWX) : ORIGIN = VUC_ENTRY, LENGTH = VUC_FRAMEBUFFER - VUC_ENTRY
}

SECTIONS
{
    .text : { *(.text.boot) *(.text) } > firmware
    .rodata : { *(.rodata) } > firmware
    .data : { *(.data) } > firmware
    .bss : { *(.bss) *(COMMON) } > firmware
    verite_framebuffer = VUC_FRAMEBUFFER;
}
