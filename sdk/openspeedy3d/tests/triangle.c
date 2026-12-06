/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vlib/vlib.h>

#include "../../shared/tests/triangle_pixels.h"

enum {
    WIDTH = 12,
    HEIGHT = 12,
    PITCH = 28,
    PADDING = 0xcd
};

#define XY(pixel) ((v_u32) ((pixel) * 65536L))
#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            printf("OpenSpeedy3D triangle check failed at line %d\n", __LINE__); \
            goto cleanup;                                                       \
        }                                                                       \
    } while (0)

static int
check_frame(v_verite *verite, v_surface *surface, enum test_frame frame)
{
    v_u32 words[PITCH * HEIGHT / sizeof(v_u32)];
    v_u32 *data = words;
    const unsigned char *bytes = (const unsigned char *) words;
    int x, y;

    memset(words, PADDING, sizeof(words));
    if (VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, WIDTH, HEIGHT,
                       PITCH, &data) != V_SUCCESS)
        return 0;
    if (data != words)
        return 0;

    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < WIDTH; ++x) {
            v_u16 actual;
            v_u16 expected = expected_pixel(frame, x, y);
            memcpy(&actual, bytes + y * PITCH + x * sizeof(actual), sizeof(actual));
            if (actual != expected) {
                printf("Pixel %d,%d expected %04x got %04x\n", x, y, expected, actual);
                return 0;
            }
        }
        for (x = WIDTH * sizeof(v_u16); x < PITCH; ++x)
            if (bytes[y * PITCH + x] != PADDING)
                return 0;
    }

    return 1;
}

int
main(void)
{
    v_verite verite = { 0 };
    v_cmdbuffer *commands = NULL;
    v_surface *surface = NULL;
    v_u32 *sample = NULL;
    v_u16 corner;
    const v_u16 first_background = 0x001f;
    const v_u16 second_background = 0x07e0;
    int result = EXIT_FAILURE;

    CHECK(V_OpenVerite(&verite, NULL) == V_OPEN_OK);
    commands = VL_CreateCmdBuffer(&verite, 0, 0);
    CHECK(commands != NULL);
    surface = VL_CreateSurface(&verite, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565, WIDTH, HEIGHT);
    CHECK(surface != NULL);

    CHECK(VL_ContextInit(commands) == V_SUCCESS);
    CHECK(VL_InstallDstBuffer(commands, surface) == V_SUCCESS);
    CHECK(VL_FillSurface(commands, surface, V_SURFACE_FRONT_BUFFER, 0, 0,
                         WIDTH, HEIGHT, first_background) == V_SUCCESS);
    CHECK(VL_SetFGColorARGB(commands, 0xffff0000UL) == V_SUCCESS);
    CHECK(VL_TriangleFill(commands, XY(2), XY(2), XY(10), XY(2), XY(2), XY(10)) == V_SUCCESS);
    CHECK(check_frame(&verite, surface, FRAME_ZERO));
    CHECK(VL_IssueCmdBuffer(&verite, commands) == V_SUCCESS);
    CHECK(check_frame(&verite, surface, FRAME_RED_TRIANGLE));

    CHECK(VL_FillSurface(commands, surface, V_SURFACE_FRONT_BUFFER, 0, 0,
                         WIDTH, HEIGHT, second_background) == V_SUCCESS);
    CHECK(VL_TriangleFill(commands, XY(3), XY(3), XY(3), XY(9), XY(9), XY(3)) == V_SUCCESS);
    CHECK(check_frame(&verite, surface, FRAME_RED_TRIANGLE));
    CHECK(VL_IssueCmdBuffer(&verite, commands) == V_SUCCESS);
    CHECK(check_frame(&verite, surface, FRAME_REVERSED));

    CHECK(VL_ReadSurface(&verite, surface, V_SURFACE_FRONT_BUFFER,
                         WIDTH - 1, HEIGHT - 1, 2, 2, sizeof(v_u16), &sample) == V_SUCCESS);
    CHECK(sample != NULL);
    memcpy(&corner, sample, sizeof(corner));
    CHECK(corner == second_background);

    {
        v_xy strip[] = { { XY(2), XY(2) }, { XY(10), XY(2) },
                         { XY(2), XY(10) }, { XY(10), XY(10) } };
        v_kfxy fan[] = {
            { 0xff00ff, 0, XY(2), XY(2) }, { 0xff00ff, 0, XY(10), XY(2) },
            { 0xff00ff, 0, XY(10), XY(10) }, { 0xff00ff, 0, XY(2), XY(10) }
        };
        v_kxyz triangle[] = { { 0xff0000, XY(2), XY(2), 1 },
                              { 0x0000ff, XY(2), XY(10), 3 },
                              { 0x00ff00, XY(10), XY(2), 2 } };

        CHECK(VL_VertexSize(V_FIFO_XY) == 8);
        CHECK(VL_VertexSize(V_FIFO_KFXY) == 16);
        CHECK(VL_VertexSize(V_FIFO_KXYZ) == 16);
        CHECK(VL_VertexSize(28) == 0);

        CHECK(VL_FillSurface(commands, surface, V_SURFACE_FRONT_BUFFER, 0, 0,
                             WIDTH, HEIGHT, first_background) == V_SUCCESS);
        strip[3].x = XY(9000);
        CHECK(VL_Tristrip(commands, V_FIFO_XY, 2, (v_u32 *) strip) == V_PARAM_ERROR);
        CHECK(VL_IssueCmdBuffer(&verite, commands) == V_SUCCESS);
        CHECK(check_frame(&verite, surface, FRAME_BLUE));

        strip[3].x = XY(10);
        CHECK(VL_SetFGColorARGB(commands, 0xffffff00UL) == V_SUCCESS);
        CHECK(VL_Tristrip(commands, V_FIFO_XY, 2, (v_u32 *) strip) == V_SUCCESS);
        memset(strip, 0, sizeof(strip));
        CHECK(VL_IssueCmdBuffer(&verite, commands) == V_SUCCESS);
        CHECK(check_frame(&verite, surface, FRAME_STRIP));

        CHECK(VL_Trifan(commands, V_FIFO_KFXY, 4, (v_u32 *) fan) == V_SUCCESS);
        CHECK(VL_IssueCmdBuffer(&verite, commands) == V_SUCCESS);
        CHECK(check_frame(&verite, surface, FRAME_FAN));

        CHECK(VL_FillSurface(commands, surface, V_SURFACE_FRONT_BUFFER, 0, 0,
                             WIDTH, HEIGHT, first_background) == V_SUCCESS);
        CHECK(VL_Triangle(commands, V_FIFO_KXYZ, (v_u32 *) triangle) == V_SUCCESS);
        CHECK(VL_IssueCmdBuffer(&verite, commands) == V_SUCCESS);
        CHECK(check_frame(&verite, surface, FRAME_GOURAUD));
    }

    CHECK(VL_DestroyCmdBuffer(commands) == V_SUCCESS);
    commands = NULL;
    CHECK(VL_DestroySurface(&verite, surface) == V_SUCCESS);
    surface = NULL;
    CHECK(V_CloseVerite(&verite) == V_SUCCESS);

    puts("OpenSpeedy3D RGB565 triangle and primitives passed");
    result = EXIT_SUCCESS;

cleanup:
    free(sample);
    if (result != EXIT_SUCCESS && verite.software != NULL)
        V_CloseVerite(&verite);
    return result;
}
