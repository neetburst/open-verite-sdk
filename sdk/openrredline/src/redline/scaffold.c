/* SPDX-License-Identifier: MIT */
#include <openrredline/redline.h>
#include <openrredline/verite.h>

unsigned int __cdecl
openrredline_redline_scaffold_version(void)
{
    return openrredline_verite_scaffold_version();
}
