# SPDX-License-Identifier: GPL-2.0-or-later
SCRIPT_NAME=elf
# The Vérité BFD target uses the generic static linker. The ELF dynamic
# emulation hooks require a different link hash entry layout.
TEMPLATE_NAME=generic
OUTPUT_FORMAT=elf32-verite
ARCH=verite
TEXT_START_ADDR=0x1000
NONPAGED_TEXT_START_ADDR=0x1000
MAXPAGESIZE=0x800
ENTRY=_start
