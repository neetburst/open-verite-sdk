/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>

#include <vlib/vlib.h>

#include "../../shared/tests/texture_pixels.h"

enum { UPLOAD_PITCH = 6, READ_PITCH = 14, PADDING = 0x7bef };

#define FIX(i) ((i) * 65536L)
#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            printf("OpenSpeedy3D texture check failed at line %d\n", __LINE__); \
            goto cleanup;                                                       \
        }                                                                       \
    } while (0)

static int
check_frame(v_verite *board, v_surface *surface, int second)
{
    union {
        v_u32 alignment;
        v_u16 pixels[TEST_FRAME_SIDE][READ_PITCH];
    } frame;
    v_u32 *readback = &frame.alignment;
    unsigned x, y;

    for (y = 0; y < TEST_FRAME_SIDE; ++y)
        for (x = 0; x < READ_PITCH; ++x)
            frame.pixels[y][x] = PADDING;
    if (VL_ReadSurface(board, surface, V_SURFACE_FRONT_BUFFER, 0, 0, TEST_FRAME_SIDE,
                       TEST_FRAME_SIDE, sizeof(frame.pixels[0]), &readback) != V_SUCCESS)
        return 0;
    for (y = 0; y < TEST_FRAME_SIDE; ++y) {
        for (x = 0; x < READ_PITCH; ++x) {
            v_u16 expected = x >= TEST_FRAME_SIDE ? PADDING : texture_expected((int) x, (int) y, second);

            if (frame.pixels[y][x] != expected) {
                printf("Texture pass %d pixel %u,%u expected %04x got %04x\n",
                       second, x, y, expected, frame.pixels[y][x]);
                return 0;
            }
        }
    }
    return 1;
}

int
main(void)
{
    v_verite board = { 0 };
    v_cmdbuffer *commands;
    v_surface *target, *textures[2];
    union {
        v_u32 alignment;
        v_u16 pixels[TEST_TEXTURE_SIDE][UPLOAD_PITCH];
    } source;
    v_xyuv vertices[] = {
        { FIX(2), FIX(2), -32768L, -32768L },
        { FIX(2), FIX(10), -32768L, 98304L },
        { FIX(10), FIX(2), 98304L, -32768L }
    };
    int pass, result = EXIT_FAILURE;
    unsigned x, y;

    CHECK(V_OpenVerite(&board, NULL) == V_OPEN_OK);
    commands = VL_CreateCmdBuffer(&board, 0, 0);
    CHECK(commands != NULL);
    target = VL_CreateSurface(&board, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565, TEST_FRAME_SIDE, TEST_FRAME_SIDE);
    CHECK(target != NULL);
    for (pass = 0; pass < 2; ++pass) {
        textures[pass] = VL_CreateSurface(&board, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565,
                                          TEST_TEXTURE_SIDE, TEST_TEXTURE_SIDE);
        CHECK(textures[pass] != NULL);
    }

    CHECK(VL_VertexSize(V_FIFO_XYUV) == sizeof(vertices[0]));
    CHECK(VL_InstallDstBuffer(commands, target) == V_SUCCESS);
    CHECK(VL_SetSrcFilter(commands, V_SRCFILTER_BILINEAR + 1) == V_PARAM_ERROR);
    CHECK(VL_SetSrcFilter(commands, V_SRCFILTER_POINT) == V_SUCCESS);
    CHECK(VL_SetSrcFunc(commands, V_SRCFUNC_REPLACE) == V_SUCCESS);
    for (pass = 0; pass < 2; ++pass) {
        for (y = 0; y < TEST_TEXTURE_SIDE; ++y)
            for (x = 0; x < UPLOAD_PITCH; ++x)
                source.pixels[y][x] = x < TEST_TEXTURE_SIDE ? texture_texel(x, y, pass) : PADDING;

        CHECK(VL_LoadSurface(commands, textures[pass], V_SURFACE_FRONT_BUFFER, 1,
                             TEST_TEXTURE_SIDE, TEST_TEXTURE_SIDE, &source.alignment) == V_PARAM_ERROR);
        CHECK(VL_LoadSurface(commands, textures[pass], V_SURFACE_FRONT_BUFFER, sizeof(source.pixels[0]),
                             TEST_TEXTURE_SIDE, TEST_TEXTURE_SIDE, &source.alignment) == V_SUCCESS);
        CHECK(VL_DestroySurface(&board, textures[pass]) == V_CMDBUFFER_INUSE);
        source.pixels[0][0] = 0;
        CHECK(VL_SetSurfaceClamp(textures[pass], (v_u32) pass, 0) == V_SUCCESS);
        CHECK(VL_InstallTextureMap(commands, textures[pass]) == V_SUCCESS);
        CHECK(VL_SetSurfaceClamp(textures[pass], 0, 1) == V_SUCCESS);
        CHECK(VL_FillSurface(commands, target, V_SURFACE_FRONT_BUFFER, 0, 0, TEST_FRAME_SIDE,
                             TEST_FRAME_SIDE, TEST_BACKGROUND) == V_SUCCESS);
        CHECK(VL_Triangle(commands, V_FIFO_XYUV, (v_u32 *) vertices) == V_SUCCESS);
        CHECK(VL_IssueCmdBuffer(&board, commands) == V_SUCCESS);
        CHECK(check_frame(&board, target, pass));
    }

    CHECK(VL_DestroySurface(&board, textures[1]) == V_SUCCESS);
    CHECK(VL_FillSurface(commands, target, V_SURFACE_FRONT_BUFFER, 0, 0, TEST_FRAME_SIDE,
                         TEST_FRAME_SIDE, 0) == V_SUCCESS);
    CHECK(VL_Triangle(commands, V_FIFO_XYUV, (v_u32 *) vertices) == V_SUCCESS);
    CHECK(VL_IssueCmdBuffer(&board, commands) == V_PARAM_ERROR);
    CHECK(check_frame(&board, target, 1));
    VL_ResetCmdBuffer(commands);
    CHECK(V_CloseVerite(&board) == V_SUCCESS);
    puts("OpenSpeedy3D RGB565 texture passed");
    result = EXIT_SUCCESS;

cleanup:
    if (board.software)
        V_CloseVerite(&board);
    return result;
}
