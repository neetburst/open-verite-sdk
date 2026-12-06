#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install the Vérité target into an unpacked GNU Binutils 2.7 tree."""

import argparse
from pathlib import Path
import shutil


HERE = Path(__file__).resolve().parent


def replace_once(source, relative, anchor, text):
    path = source / relative
    contents = path.read_bytes()
    original = anchor.encode("ascii")
    modified = text.encode("ascii")
    if modified in contents:
        return
    if contents.count(original) != 1:
        raise ValueError(f"{relative}: expected exactly one matching Binutils 2.7 line")
    path.write_bytes(contents.replace(original, modified, 1))


def install(source):
    if b"VERSION=2.7" not in (source / "binutils/Makefile.in").read_bytes().splitlines():
        raise ValueError("expected a GNU Binutils 2.7 source tree")

    def add(relative, anchor, text):
        replace_once(source, relative, anchor, anchor + text)

    add("config.sub", "# Decode aliases for certain CPU-COMPANY combinations.\ncase $basic_machine in\n",
        "\tverite) basic_machine=verite-unknown ;;\n\tverite-*) ;;\n")
    add("include/elf/common.h", "#define EM_860\t\t7\t/* Intel 80860 */\n",
        "#define EM_VERITE\t0x3d32\t/* Rendition Verite */\n")

    add("bfd/archures.c", ".  bfd_arch_i860,      {* Intel 860 *}\n",
        ".  bfd_arch_verite,    {* Rendition Verite *}\n")
    add("bfd/bfd-in2.h", "  bfd_arch_i860,       /* Intel 860 */\n",
        "  bfd_arch_verite,     /* Rendition Verite */\n")
    add("bfd/archures.c", "extern const bfd_arch_info_type bfd_i860_arch;\n",
        "extern const bfd_arch_info_type bfd_verite_arch;\n")
    add("bfd/archures.c", "  &bfd_i860_arch,\n", "  &bfd_verite_arch,\n")
    add("bfd/config.bfd", 'case "${targ_cpu}" in\n', "verite) targ_archs=bfd_verite_arch ;;\n")
    add("bfd/config.bfd", 'case "${targ}" in\n',
        "  verite-*-elf)\n    targ_defvec=bfd_elf32_verite_vec\n    ;;\n")
    for path in ("bfd/configure", "bfd/configure.in"):
        add(path, '    bfd_elf32_i860_vec)\t\ttb="$tb elf32-i860.o elf32.o $elf" ;;\n',
            '    bfd_elf32_verite_vec)\t\ttb="$tb elf32-verite.o elf32.o $elf" ;;\n')
    add("bfd/targets.c", "extern const bfd_target bfd_elf32_i860_vec;\n",
        "extern const bfd_target bfd_elf32_verite_vec;\n")
    add("bfd/targets.c", "\t&bfd_elf32_i860_vec,\n", "\t&bfd_elf32_verite_vec,\n")
    add("bfd/elf.c", "    case bfd_arch_i860:\n      i_ehdrp->e_machine = EM_860;\n      break;\n",
        "    case bfd_arch_verite:\n      i_ehdrp->e_machine = EM_VERITE;\n      break;\n")
    for extension in (".c", ".o"):
        for basename in ("cpu", "elf32"):
            add("bfd/Makefile.in", f"\t{basename}-i860{extension} \\\n",
                f"\t{basename}-verite{extension} \\\n")
    add("bfd/Makefile.in", "elf32-i860.o: elf32-i860.c elf-bfd.h $(INCDIR)/elf/common.h \\\n"
        "  $(INCDIR)/elf/internal.h $(INCDIR)/elf/external.h $(INCDIR)/bfdlink.h \\\n"
        "  elf32-target.h\n", "elf32-verite.o: elf32-verite.c elf-bfd.h elf32-target.h\n")
    for path in ("opcodes/configure", "opcodes/configure.in"):
        add(path, "\tbfd_i860_arch)\t\t;;\n", '    bfd_verite_arch) ta="$ta verite-dis.o" ;;\n')
    add("opcodes/Makefile.in", "\thppa-dis.o i386-dis.o i960-dis.o m68k-dis.o m68k-opc.o \\\n",
        "\tverite-dis.o \\\n")
    add("opcodes/disassemble.c", "#define ARCH_i960\n", "#define ARCH_verite\n")
    add("opcodes/disassemble.c", "#ifdef ARCH_i960\n    case bfd_arch_i960:\n      disassemble = print_insn_i960;\n      break;\n#endif\n",
        "#ifdef ARCH_verite\n    case bfd_arch_verite:\n      disassemble = print_insn_verite;\n      break;\n#endif\n")
    add("include/dis-asm.h", "extern int print_insn_i960\t\tPARAMS ((bfd_vma, disassemble_info*));\n",
        "extern int print_insn_verite PARAMS ((bfd_vma, disassemble_info*));\n")
    for path in ("gas/configure", "gas/configure.in"):
        add(path, '    case ${generic_target} in\n', '      verite-*-elf)       fmt=elf ;;\n')
    add("gas/app.c", "  lex['\\t'] = LEX_IS_WHITESPACE;\n",
        "  lex['\\r'] = LEX_IS_WHITESPACE;\n")

    add("ld/configure.tgt", 'case "${targ}" in\n', "verite-*-elf)\t\ttarg_emul=elf32_verite ;;\n")
    add("ld/Makefile.in", "\teelf_i386.o \\\n", "\teelf32_verite.o \\\n")
    makefile = "ld/Makefile.in"
    emulation_rule = (
        "\neelf32_verite.c: $(srcdir)/emulparams/elf32_verite.sh "
        "$(srcdir)/emultempl/generic.em $(srcdir)/scripttempl/elf.sc ${GEN_DEPENDS}\n"
        "\t${GENSCRIPTS} elf32_verite \"$(tdir_elf32_verite)\"\n"
    )
    old_rule = emulation_rule.replace("generic.em", "elf32.em")
    if old_rule.encode("ascii") in (source / makefile).read_bytes():
        replace_once(source, makefile, old_rule, emulation_rule)
    add(makefile, "GEN_DEPENDS = $(srcdir)/genscripts.sh $(srcdir)/emultempl/stringify.sed\n", emulation_rule)

    replace_once(source, "binutils/objcopy.c", "  if (mkdir (dir, 0700) != 0)\n",
                 "#if defined (__MINGW32__)\n"
                 "  if (mkdir (dir) != 0)\n"
                 "#else\n"
                 "  if (mkdir (dir, 0700) != 0)\n"
                 "#endif\n")
    replace_once(source, "libiberty/strsignal.c", "extern const char * const sys_siglist[];\n",
                 "#ifndef __CYGWIN__\n"
                 "extern const char * const sys_siglist[];\n"
                 "#endif\n")

    for folder in ("bfd", "gas", "include", "ld", "opcodes"):
        for path in (HERE / folder).rglob("*"):
            if path.is_file():
                output = source / path.relative_to(HERE)
                if not output.is_file() or output.read_bytes() != path.read_bytes():
                    shutil.copyfile(path, output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="unpacked GNU Binutils 2.7 source tree")
    args = parser.parse_args()
    try:
        install(args.source)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
