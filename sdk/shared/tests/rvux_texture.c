/* SPDX-License-Identifier: MIT */
/* Standalone RVUX differential test. This file is outside the SDK libraries. */
#include <stdio.h>
#include <string.h>

#include "d3d_raster.h"
#include "texture_pixels.h"

static unsigned char vram[2 * 1024 * 1024];
static rdv_risc risc;

static int
check_frame(rdv_chip chip, int second)
{
    rdv_memory memory = { .local = vram, .local_bytes = sizeof(vram) };
    vn_d3d_batch batch = {
        .width = TEST_FRAME_SIDE, .height = TEST_FRAME_SIDE,
        .pitch = vn_d3d_pitch(TEST_FRAME_SIDE * 2),
        .texture_width = TEST_TEXTURE_SIDE, .texture_height = TEST_TEXTURE_SIDE,
        .texture_pitch = vn_d3d_pitch(TEST_TEXTURE_SIDE * 2),
        .texture_format = VN_D3D_RGB565,
        .flags = second ? VN_D3D_CLAMP_U : 0
    };
    /* RVUX's transformed-vertex path uses integral sample centers. */
    const vn_d3d_vertex vertices[] = {
        { .x = 1.5f, .y = 1.5f, .rhw = 1, .u = -0.5f, .v = -0.5f },
        { .x = 9.5f, .y = 1.5f, .rhw = 1, .u =  1.5f, .v = -0.5f },
        { .x = 1.5f, .y = 9.5f, .rhw = 1, .u = -0.5f, .v =  1.5f }
    };
    unsigned texture_base = vn_d3d_texture_offset(batch.pitch, batch.height);
    unsigned x, y;
    rdv_result result;

    memset(vram, 0, sizeof(vram));
    rdv_risc_init(&risc, chip, &memory);
    for (y = 0; y < TEST_TEXTURE_SIDE; ++y)
        for (x = 0; x < TEST_TEXTURE_SIDE; ++x)
            if (rdv_memory_write(&memory, texture_base + y * batch.texture_pitch + x * 2,
                                 2, texture_texel(x, y, second)) != RDV_OK)
                return 0;
    for (y = 0; y < TEST_FRAME_SIDE; ++y)
        for (x = 0; x < TEST_FRAME_SIDE; ++x)
            if (rdv_memory_write(&memory, VN_FIRST_SURFACE + y * batch.pitch + x * 2,
                                 2, TEST_BACKGROUND) != RDV_OK)
                return 0;

    result = rvux_d3d_raster(&risc, chip != RDV_CHIP_V1000, &batch, vertices, 3);
    if (result != RDV_OK) {
        fprintf(stderr, "RVUX draw failed with result %d\n", (int) result);
        return 0;
    }
    for (y = 0; y < TEST_FRAME_SIDE; ++y) {
        for (x = 0; x < TEST_FRAME_SIDE; ++x) {
            uint32_t pixel = 0;
            unsigned short expected = texture_expected((int) x, (int) y, second);

            if (rdv_memory_read(&memory, VN_FIRST_SURFACE + y * batch.pitch + x * 2,
                                2, &pixel) != RDV_OK || pixel != expected) {
                fprintf(stderr, "RVUX profile %d pass %d at (%u,%u) expected %04x got %04x\n",
                        (int) chip, second, x, y, (unsigned) expected, (unsigned) pixel);
                return 0;
            }
        }
    }
    return 1;
}

int
main(void)
{
    if (!check_frame(RDV_CHIP_V1000, 0) || !check_frame(RDV_CHIP_V1000, 1)
        || !check_frame(RDV_CHIP_V2200, 0) || !check_frame(RDV_CHIP_V2200, 1))
        return 1;
    puts("Standalone RVUX V1000 and V2200 matched both RGB565 texture frames.");
    return 0;
}
