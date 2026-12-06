/* SPDX-License-Identifier: GPL-2.0-or-later */
#define TC_VERITE 1
#define TARGET_ARCH bfd_arch_verite
#define TARGET_FORMAT "elf32-verite"
#define TARGET_BYTES_BIG_ENDIAN 1
#define md_number_to_chars number_to_chars_bigendian
#define md_operand(expr) ((void) 0)
#define md_undefined_symbol(name) 0
#define md_convert_frag(abfd, segment, frag) as_fatal ("unimplemented relaxation")
#define md_estimate_size_before_relax(frag, segment) (as_fatal ("unimplemented relaxation"), 0)
