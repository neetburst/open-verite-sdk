/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "bfd.h"
#include "sysdep.h"
#include "libbfd.h"
#include "elf-bfd.h"

/* These relocation numbers define the open target's object interface. */
enum verite_relocation {
    R_VERITE_NONE, R_VERITE_32, R_VERITE_PC16, R_VERITE_PC24,
    R_VERITE_ABS24, R_VERITE_HI16, R_VERITE_LO16
};

static bfd_reloc_status_type
verite_branch_reloc (bfd *abfd, arelent *reloc, asymbol *symbol, PTR data,
                     asection *section, bfd *output, char **error)
{
    asection *target = symbol->section;
    if (!output && !bfd_is_und_section (target) && target->output_section) {
        bfd_vma value = symbol->value + target->output_section->vma
                     + target->output_offset + reloc->addend;
        if (reloc->howto->pc_relative) {
            value -= section->output_section->vma + section->output_offset + reloc->address;
        } else if (value <= 0xffffffffUL && (value & 0x80000000UL)) {
            /* The absolute field denotes a signed word address even on LP64. */
            reloc->addend += ~(bfd_vma) 0xffffffffUL;
        }
        if (value & 3) {
            if (error)
                *error = "Verite branch target is not word-aligned";
            return bfd_reloc_dangerous;
        }
    }
    return bfd_elf_generic_reloc (abfd, reloc, symbol, data, section, output, error);
}

static reloc_howto_type verite_relocations[] = {
    HOWTO (R_VERITE_NONE, 0, 0, 0, false, 0, complain_overflow_dont,
           bfd_elf_generic_reloc, "R_VERITE_NONE", false, 0, 0, false),
    HOWTO (R_VERITE_32, 0, 2, 32, false, 0, complain_overflow_bitfield,
           bfd_elf_generic_reloc, "R_VERITE_32", false, 0, 0xffffffff, false),
    HOWTO (R_VERITE_PC16, 2, 2, 16, true, 8, complain_overflow_signed,
           verite_branch_reloc, "R_VERITE_PC16", false, 0, 0x00ffff00, true),
    HOWTO (R_VERITE_PC24, 2, 2, 24, true, 0, complain_overflow_signed,
           verite_branch_reloc, "R_VERITE_PC24", false, 0, 0x00ffffff, true),
    HOWTO (R_VERITE_ABS24, 2, 2, 24, false, 0, complain_overflow_signed,
           verite_branch_reloc, "R_VERITE_ABS24", false, 0, 0x00ffffff, false),
    HOWTO (R_VERITE_HI16, 16, 2, 16, false, 0, complain_overflow_dont,
           bfd_elf_generic_reloc, "R_VERITE_HI16", false, 0, 0x0000ffff, false),
    HOWTO (R_VERITE_LO16, 0, 2, 16, false, 0, complain_overflow_dont,
           bfd_elf_generic_reloc, "R_VERITE_LO16", false, 0, 0x0000ffff, false)
};

static reloc_howto_type *
verite_reloc_type_lookup (bfd *abfd, bfd_reloc_code_real_type code)
{
    switch (code) {
    case BFD_RELOC_NONE: return &verite_relocations[R_VERITE_NONE];
    case BFD_RELOC_32: return &verite_relocations[R_VERITE_32];
    case BFD_RELOC_16_PCREL_S2: return &verite_relocations[R_VERITE_PC16];
    case BFD_RELOC_24_PCREL: return &verite_relocations[R_VERITE_PC24];
    case BFD_RELOC_26: return &verite_relocations[R_VERITE_ABS24];
    case BFD_RELOC_HI16: return &verite_relocations[R_VERITE_HI16];
    case BFD_RELOC_LO16: return &verite_relocations[R_VERITE_LO16];
    default: return 0;
    }
}

static void
verite_reloc_info (bfd *abfd, arelent *reloc, Elf_Internal_Rela *rela)
{
    unsigned int type = ELF32_R_TYPE (rela->r_info);
    bfd_vma addend = (bfd_vma) rela->r_addend;
    /* Binutils 2.7 reads the ELF32 addend as an unsigned word. */
    if (addend & 0x80000000UL)
        reloc->addend = addend | ~(bfd_vma) 0xffffffffUL;
    if (type < sizeof verite_relocations / sizeof *verite_relocations) {
        reloc->howto = &verite_relocations[type];
    } else {
        static reloc_howto_type unsupported =
            HOWTO (0, 0, 3, 0, false, 0, complain_overflow_dont,
                   0, "unsupported Verite relocation", false, 0, 0, false);
        reloc->howto = &unsupported;
    }
}

#define bfd_elf32_bfd_reloc_type_lookup verite_reloc_type_lookup
#define elf_info_to_howto verite_reloc_info

#define TARGET_BIG_SYM bfd_elf32_verite_vec
#define TARGET_BIG_NAME "elf32-verite"
#define ELF_ARCH bfd_arch_verite
#define ELF_MACHINE_CODE EM_VERITE
#define ELF_MAXPAGESIZE 0x800

#include "elf32-target.h"
