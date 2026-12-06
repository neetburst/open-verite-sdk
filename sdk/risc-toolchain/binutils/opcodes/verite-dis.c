/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dis-asm.h"
#include "opcode/verite.h"

int
print_insn_verite (bfd_vma address, disassemble_info *info)
{
    bfd_byte bytes[4];
    bfd_vma value;
    unsigned int i, major, d, s2, s1, field, bits, width;
    long displacement;
    int status = info->read_memory_func (address, bytes, 4, info);

    if (status != 0) {
        info->memory_error_func (status, address, info);
        return -1;
    }
    value = bfd_getb32 (bytes);
    major = bytes[0];
    d = bytes[1];
    s2 = bytes[2];
    s1 = bytes[3];

    if (value == 0) {
        info->fprintf_func (info->stream, "nop");
        return 4;
    }
    for (i = 0; i < sizeof opcodes / sizeof *opcodes; ++i) {
        const struct opcode *op = &opcodes[i];
        if (op->code != major)
            continue;
        info->fprintf_func (info->stream, "%s", op->name);
        switch (op->form) {
        case NONE:
            break;
        case REG:
            info->fprintf_func (info->stream, " r%u", d);
            break;
        case REG16:
            info->fprintf_func (info->stream, " r%u, 0x%04x", d, (s2 << 8) | s1);
            break;
        case RLINK:
        case RR:
            info->fprintf_func (info->stream, " r%u, r%u", d, s1);
            break;
        case PIXEL_IMM:
            info->fprintf_func (info->stream, " %u, 0x%04x", s1, (d << 8) | s2);
            break;
        case PIXEL_REG:
            info->fprintf_func (info->stream, " %u, r%u", s1, s2);
            break;
        case PIXEL_INDIRECT:
            info->fprintf_func (info->stream, " (r%u), r%u", s1, s2);
            break;
        case RR8:
            info->fprintf_func (info->stream, " r%u, r%u, %u", d, s2, s1);
            break;
        case RRR:
            info->fprintf_func (info->stream, " r%u, r%u, r%u", d, s2, s1);
            break;
        case LOAD:
            width = 1U << (major - 0x70);
            info->fprintf_func (info->stream, " r%u, %u(r%u)", d, width * s2, s1);
            break;
        case STORE:
            width = 1U << (major - 0x78);
            info->fprintf_func (info->stream, " %u(r%u), r%u", width * d, s1, s2);
            break;
        case BRANCH:
        case JUMP:
        case ABS_JUMP:
            if (op->form == BRANCH) {
                info->fprintf_func (info->stream, " r%u, ", s1);
                bits = 16;
                field = (d << 8) | s2;
            } else {
                info->fprintf_func (info->stream, " ");
                bits = 24;
                field = (d << 16) | (s2 << 8) | s1;
            }
            displacement = (long) field;
            if (field & (1U << (bits - 1)))
                displacement -= 1L << bits;
            if (op->form == ABS_JUMP)
                info->print_address_func ((bfd_vma) (4 * displacement) & 0xffffffffUL, info);
            else
                info->print_address_func (((address + 4) & 0xff000000UL)
                    | ((address + 4 + 4 * displacement) & 0xffffffUL), info);
            break;
        }
        return 4;
    }
    info->fprintf_func (info->stream, ".long 0x%08lx", (unsigned long) value);
    return 4;
}
