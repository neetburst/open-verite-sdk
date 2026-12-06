/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>

#include <openspeedy3d/scaffold.h>

int
main(void)
{
    if (openspeedy3d_scaffold_version() != 1u) {
        puts("Unexpected OpenSpeedy3D scaffold version");
        return EXIT_FAILURE;
    }

    puts("OpenSpeedy3D DOS link probe passed");
    return EXIT_SUCCESS;
}
