/* SPDX-License-Identifier: MIT */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <openrredline/redline.h>
#include <openrredline/verite.h>
#include <openverite/scaffold.h>

/* An OS entry point keeps this test independent of the C runtime. */
void WINAPI
openrredline_smoke_entry(void)
{
    if (openrredline_verite_scaffold_version() != OPENVERITE_SCAFFOLD_VERSION)
        ExitProcess(1);
    if (openrredline_redline_scaffold_version() != OPENVERITE_SCAFFOLD_VERSION)
        ExitProcess(2);
    ExitProcess(0);
}
