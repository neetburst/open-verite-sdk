/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "bfd.h"
#include "sysdep.h"
#include "libbfd.h"

const bfd_arch_info_type bfd_verite_arch = {
    32, 32, 8, bfd_arch_verite, 0,
    "verite", "verite", 2, true,
    bfd_default_compatible, bfd_default_scan, 0
};
