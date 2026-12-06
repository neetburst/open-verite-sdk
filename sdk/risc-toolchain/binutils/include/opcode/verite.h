/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OPCODE_VERITE_H
#define OPCODE_VERITE_H

enum operand_form {
    NONE, REG, REG16, RR8, RRR, RR, LOAD, STORE, BRANCH, JUMP, ABS_JUMP, RLINK,
    PIXEL_IMM, PIXEL_REG, PIXEL_INDIRECT
};

static const struct opcode {
    const char *name;
    unsigned int code;
    enum operand_form form;
} opcodes[] = {
    { "add", 0x10, RRR }, { "addi", 0x00, RR8 },
    { "and", 0x14, RRR }, { "andi", 0x04, RR8 },
    { "andn", 0x12, RRR }, { "andni", 0x02, RR8 },
    { "bez", 0x60, BRANCH }, { "bnez", 0x61, BRANCH },
    { "bgez", 0x62, BRANCH }, { "blz", 0x63, BRANCH },
    { "bgz", 0x64, BRANCH }, { "blez", 0x65, BRANCH },
    { "b", 0x68, JUMP }, { "rjmp", 0x68, JUMP },
    { "rjmpl", 0x6a, JUMP }, { "jmprl", 0x6f, RLINK },
    { "getpc", 0x6b, REG }, { "jmp", 0x6c, ABS_JUMP },
    { "jmpl", 0x6e, ABS_JUMP },
    { "halt", 0x6d, NONE }, { "nop", 0x00, NONE },
    { "li", 0x76, REG16 }, { "lui", 0x77, REG16 },
    { "lw", 0x72, LOAD }, { "lh", 0x71, LOAD }, { "lb", 0x70, LOAD },
    { "sw", 0x7a, STORE }, { "sh", 0x79, STORE }, { "sb", 0x78, STORE },
    { "or", 0x15, RRR }, { "ori", 0x05, RR8 },
    { "sub", 0x11, RRR }, { "subi", 0x01, RR8 },
    { "xor", 0x17, RRR }, { "xori", 0x07, RR8 },
    { "nor", 0x16, RRR }, { "nori", 0x06, RR8 },
    { "mul", 0x18, RRR }, { "muli", 0x08, RR8 },
    { "abs", 0x52, RR },
    { "rotr", 0x54, RRR }, { "rotri", 0x44, RR8 },
    { "sl", 0x55, RRR }, { "sli", 0x45, RR8 },
    { "asr", 0x56, RRR }, { "asri", 0x46, RR8 },
    { "sr", 0x57, RRR }, { "sri", 0x47, RR8 },
    { "slt", 0x58, RRR }, { "slti", 0x48, RR8 },
    { "sltu", 0x59, RRR }, { "sltui", 0x49, RR8 },
    { "seq", 0x5a, RRR }, { "seqi", 0x4a, RR8 },
    { "min", 0x5c, RRR }, { "mini", 0x4c, RR8 },
    { "max", 0x5d, RRR }, { "maxi", 0x4d, RR8 },
    { "sprii", 0x4e, PIXEL_IMM }, { "spri", 0x4f, PIXEL_REG },
    { "spr", 0x5f, PIXEL_INDIRECT },
    { "step.xy", 0xd0, RRR }, { "step.q", 0xd1, RRR },
    { "step.rv", 0xd2, RRR }, { "step.iu", 0xd3, RRR },
    { "step.f", 0xd4, RRR }, { "step.gb", 0xd5, RRR },
    { "step.za", 0xd6, RRR }, { "step.cnt", 0xd7, RRR },
    { "stepv.xy", 0xd8, RRR }, { "rdraw4", 0xfb, RRR },
    { "mbltfo", 0xe7, RRR }, { "fill", 0xe8, RRR },
    { "mbrush", 0xe9, RRR }, { "mblt", 0xea, RRR }, { "mbltf", 0xeb, RRR },
    { "cbrush8", 0xec, RRR }, { "cbrush16", 0xed, RRR }, { "cbrush32", 0xee, RRR },
    { "cbltf", 0xef, RRR }, { "tri", 0xfe, RRR }
};

#endif
