/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "as.h"
#include "subsegs.h"
#include "struc-symbol.h"
#include <ctype.h>
#include "opcode/verite.h"

const char comment_chars[] = ";";
const char line_comment_chars[] = "#";
const char line_separator_chars[] = "";
const char EXP_CHARS[] = "eE";
const char FLT_CHARS[] = "fFdD";
const pseudo_typeS md_pseudo_table[] = {
    { "word", cons, 4 }, { "half", cons, 2 }, { "align", s_align_ptwo, 0 },
    { 0, 0, 0 }
};
const char *md_shortopts = "";
struct option md_longopts[] = {{ 0, 0, 0, 0 }};
size_t md_longopts_size = sizeof md_longopts;
const int md_short_jump_size = 4;
const int md_long_jump_size = 4;

static char *
skip_space (char *p)
{
    while (*p == ' ' || *p == '\t')
        ++p;
    return p;
}

static int
consume (char **cursor, char token)
{
    char *p = skip_space (*cursor);
    if (*p != token)
        return 0;
    *cursor = p + 1;
    return 1;
}

static int
parse_register (char **cursor, unsigned int *reg)
{
    char *p = skip_space (*cursor);
    unsigned int bias = 0;
    if (*p == '%')
        ++p;
    if (strncmp (p, "zero", 4) == 0) {
        *reg = 0;
        *cursor = p + 4;
        return 1;
    }
    if (strncmp (p, "ra", 2) == 0) {
        *reg = 254;
        *cursor = p + 2;
        return 1;
    }
    if (*p == 'a')
        bias = 128;
    else if (*p != 'r')
        return 0;
    ++p;
    if (! isdigit ((unsigned char) *p))
        return 0;
    *reg = bias;
    while (isdigit ((unsigned char) *p)) {
        unsigned int next = *reg - bias;
        *reg = bias + 10 * next + (unsigned int) (*p++ - '0');
        if (*reg > 255 || (bias && *reg > 191))
            return 0;
    }
    *cursor = p;
    return 1;
}

static void
parse_expression (char **cursor, expressionS *result)
{
    char *saved = input_line_pointer;
    input_line_pointer = skip_space (*cursor);
    expression (result);
    *cursor = input_line_pointer;
    input_line_pointer = saved;
}

static int
parse_immediate (char **cursor, unsigned int max, unsigned int *value)
{
    expressionS expr;
    parse_expression (cursor, &expr);
    if (expr.X_op != O_constant || expr.X_add_number < 0 || (valueT) expr.X_add_number > max)
        return 0;
    *value = (unsigned int) expr.X_add_number;
    return 1;
}

static int
parse_imm16 (char **cursor, unsigned int *value, expressionS *target,
             bfd_reloc_code_real_type *relocation)
{
    char *p = skip_space (*cursor);

    if (strncmp (p, "%hi(", 4) == 0 || strncmp (p, "%lo(", 4) == 0) {
        int high = p[1] == 'h';
        p += 4;
        parse_expression (&p, target);
        if (! consume (&p, ')'))
            return 0;
        if (target->X_op == O_symbol)
            *relocation = high ? BFD_RELOC_HI16 : BFD_RELOC_LO16;
        else if (target->X_op == O_constant)
            *value = ((valueT) target->X_add_number >> (high ? 16 : 0)) & 0xffff;
        else
            return 0;
        *cursor = p;
        return 1;
    }
    parse_expression (&p, target);
    if (target->X_op != O_constant || target->X_add_number < -32768
        || target->X_add_number > 65535)
        return 0;
    *value = (unsigned int) target->X_add_number & 0xffff;
    *cursor = p;
    return 1;
}

static int
parse_memory (char **cursor, unsigned int size, unsigned int *disp, unsigned int *base)
{
    if (! parse_immediate (cursor, 255 * size, disp) || *disp % size != 0
        || ! consume (cursor, '(') || ! parse_register (cursor, base)
        || ! consume (cursor, ')'))
        return 0;
    *disp /= size;
    return 1;
}

void
md_assemble (char *line)
{
    unsigned int index, d = 0, s2 = 0, s1 = 0, immediate = 0;
    unsigned int word, size;
    bfd_reloc_code_real_type relocation = BFD_RELOC_NONE;
    int pc_relative = 0;
    expressionS target;
    const struct opcode *op = 0;
    char *output;
    char *p = line;

    while (isalnum ((unsigned char) *p) || *p == '.')
        ++p;
    for (index = 0; index < sizeof opcodes / sizeof *opcodes; ++index) {
        if ((size_t) (p - line) == strlen (opcodes[index].name)
            && strncmp (line, opcodes[index].name, p - line) == 0) {
            op = &opcodes[index];
            break;
        }
    }
    if (! op) {
        as_bad ("unknown Verite instruction: %s", line);
        return;
    }

    word = op->code << 24;
    switch (op->form) {
    case NONE:
        break;
    case REG:
        if (! parse_register (&p, &d))
            goto invalid;
        word |= d << 16;
        break;
    case REG16:
        if (! parse_register (&p, &d) || ! consume (&p, ',')
            || ! parse_imm16 (&p, &immediate, &target, &relocation))
            goto invalid;
        word |= (d << 16) | immediate;
        break;
    case RLINK:
    case RR:
        if (! parse_register (&p, &d) || ! consume (&p, ',') || ! parse_register (&p, &s1))
            goto invalid;
        word |= (d << 16) | s1;
        break;
    case PIXEL_IMM:
        if (! parse_immediate (&p, 255, &s1) || ! consume (&p, ',')
            || ! parse_immediate (&p, 65535, &immediate))
            goto invalid;
        word |= (immediate << 8) | s1;
        break;
    case PIXEL_REG:
        if (! parse_immediate (&p, 255, &s1) || ! consume (&p, ',')
            || ! parse_register (&p, &s2))
            goto invalid;
        word |= (s2 << 8) | s1;
        break;
    case PIXEL_INDIRECT:
        if (! consume (&p, '(') || ! parse_register (&p, &s1) || ! consume (&p, ')')
            || ! consume (&p, ',') || ! parse_register (&p, &s2))
            goto invalid;
        word |= (s2 << 8) | s1;
        break;
    case RR8:
    case RRR:
        if (! parse_register (&p, &d) || ! consume (&p, ',') || ! parse_register (&p, &s2)
            || ! consume (&p, ','))
            goto invalid;
        if (op->form == RR8 ? ! parse_immediate (&p, 255, &s1) : ! parse_register (&p, &s1))
            goto invalid;
        word |= (d << 16) | (s2 << 8) | s1;
        break;
    case LOAD:
        size = 1U << (op->code - 0x70);
        if (! parse_register (&p, &d) || ! consume (&p, ',') || ! parse_memory (&p, size, &s2, &s1))
            goto invalid;
        word |= (d << 16) | (s2 << 8) | s1;
        break;
    case STORE:
        size = 1U << (op->code - 0x78);
        if (! parse_memory (&p, size, &d, &s1) || ! consume (&p, ',') || ! parse_register (&p, &s2))
            goto invalid;
        word |= (d << 16) | (s2 << 8) | s1;
        break;
    case BRANCH:
        if (! parse_register (&p, &s1) || ! consume (&p, ','))
            goto invalid;
        word |= s1;
        relocation = BFD_RELOC_16_PCREL_S2;
        pc_relative = 1;
        parse_expression (&p, &target);
        if (target.X_op != O_symbol)
            goto invalid;
        break;
    case JUMP:
        relocation = BFD_RELOC_24_PCREL;
        pc_relative = 1;
        parse_expression (&p, &target);
        if (target.X_op != O_symbol)
            goto invalid;
        break;
    case ABS_JUMP:
        parse_expression (&p, &target);
        if (target.X_op == O_symbol)
            relocation = BFD_RELOC_26;
        else if (target.X_op == O_constant && target.X_add_number % 4 == 0
                 && target.X_add_number >= -0x2000000L && target.X_add_number <= 0x1fffffcL)
            word |= ((unsigned int) (target.X_add_number / 4)) & 0xffffff;
        else
            goto invalid;
        break;
    }
    if (*skip_space (p) != '\0')
        goto invalid;
    output = frag_more (4);
    md_number_to_chars (output, word, 4);
    if (relocation != BFD_RELOC_NONE)
        fix_new_exp (frag_now, output - frag_now->fr_literal, 4, &target, pc_relative, relocation);
    return;

invalid:
    as_bad ("invalid operands for %s", op->name);
}

int
md_apply_fix (fixS *fix, valueT *value)
{
    char *bytes = fix->fx_frag->fr_literal + fix->fx_where;
    offsetT displacement = (offsetT) *value;
    unsigned int branch_bytes = 0;
    unsigned int bits;

    if (fix->fx_r_type == BFD_RELOC_16_PCREL_S2)
        branch_bytes = 2;
    else if (fix->fx_r_type == BFD_RELOC_24_PCREL || fix->fx_r_type == BFD_RELOC_26)
        branch_bytes = 3;

    if (fix->fx_addsy != 0) {
        fix->fx_addnumber = fix->fx_offset;
        if (branch_bytes && fix->fx_pcrel)
            fix->fx_addnumber -= 4;
        if (branch_bytes && fix->fx_offset % 4 != 0)
            as_bad_where (fix->fx_file, fix->fx_line, "branch addend must be word-aligned");
        return 1;
    }
    if (fix->fx_r_type == BFD_RELOC_HI16 || fix->fx_r_type == BFD_RELOC_LO16) {
        unsigned int shift = fix->fx_r_type == BFD_RELOC_HI16 ? 16 : 0;
        md_number_to_chars (bytes + 2, *value >> shift, 2);
    } else if (! branch_bytes) {
        md_number_to_chars (bytes, *value, fix->fx_size);
    } else {
        bits = branch_bytes * 8;
        if (displacement % 4 != 0 || displacement / 4 < -(1L << (bits - 1))
            || displacement / 4 >= (1L << (bits - 1)))
            as_bad_where (fix->fx_file, fix->fx_line, "branch target is unaligned or out of range");
        else
            md_number_to_chars (bytes + 1, (valueT) (displacement / 4), branch_bytes);
    }
    fix->fx_done = 1;
    return 1;
}

arelent *
tc_gen_reloc (asection *section, fixS *fix)
{
    arelent *reloc = (arelent *) xmalloc (sizeof *reloc);
    reloc->howto = bfd_reloc_type_lookup (stdoutput, fix->fx_r_type);
    if (! reloc->howto) {
        as_bad_where (fix->fx_file, fix->fx_line, "unsupported Verite relocation");
        free (reloc);
        return 0;
    }
    reloc->sym_ptr_ptr = &fix->fx_addsy->bsym;
    reloc->address = fix->fx_frag->fr_address + fix->fx_where;
    reloc->addend = fix->fx_addnumber;
    return reloc;
}

long md_pcrel_from (fixS *fix) { return fix->fx_frag->fr_address + fix->fx_where + 4; }
valueT md_section_align (segT segment, valueT size) { return size; }
void md_begin (void) { }
int md_parse_option (int key, char *argument) { return 0; }
void md_show_usage (FILE *stream) { }
char *md_atof (int type, char *bytes, int *size) { *size = 0; return "floating literal unsupported"; }

void
md_create_short_jump (char *ptr, addressT from, addressT to, fragS *frag, symbolS *symbol)
{
    as_fatal ("unimplemented short jump relaxation");
}

void
md_create_long_jump (char *ptr, addressT from, addressT to, fragS *frag, symbolS *symbol)
{
    as_fatal ("unimplemented long jump relaxation");
}
