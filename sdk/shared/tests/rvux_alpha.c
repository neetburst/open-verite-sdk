/* SPDX-License-Identifier: MIT */
/* Link with standalone RVUX's native renderer and rdv2x. */
#include <stdio.h>
#include <string.h>

#include "d3d_raster.h"
#include "alpha_pixels.h"

static unsigned char vram[2 * 1024 * 1024];
static unsigned short framebuffer[ALPHA_HEIGHT][ALPHA_WIDTH];
static rdv_risc risc;

static int
check_scene(enum alpha_pass pass, const char *path)
{
    rdv_memory memory = { .local = vram, .local_bytes = sizeof(vram) };
    unsigned pitch = vn_d3d_pitch(ALPHA_WIDTH * 2);
    vn_d3d_batch batch = {
        .width = ALPHA_WIDTH, .height = ALPHA_HEIGHT, .pitch = pitch,
        .texture_width = ALPHA_TEX_SIDE, .texture_height = ALPHA_TEX_SIDE,
        .texture_pitch = vn_d3d_pitch(ALPHA_TEX_SIDE * 2),
        .texture_format = pass == ALPHA_MASK ? VN_D3D_ARGB1555 : VN_D3D_ARGB4444,
        .flags = pass == ALPHA_MODULATE ? VN_D3D_MODULATE : 0,
        .blend = pass == ALPHA_OPAQUE ? 0 : VN_D3D_BLEND_ENABLED | 0x32u
    };
    vn_d3d_batch overlay = {
        .width = ALPHA_WIDTH, .height = ALPHA_HEIGHT, .pitch = pitch,
        .blend = VN_D3D_BLEND_ENABLED | 0x32u
    };
    /* Standalone RVUX's transformed-vertex API samples at integer centers. */
    const vn_d3d_vertex panel[] = {
        { .x = ALPHA_LEFT - .5f, .y = ALPHA_TOP - .5f, .diffuse = ALPHA_TINT, .u = 0, .v = 0 },
        { .x = ALPHA_RIGHT - .5f, .y = ALPHA_TOP - .5f, .diffuse = ALPHA_TINT, .u = 1, .v = 0 },
        { .x = ALPHA_LEFT - .5f, .y = ALPHA_BOTTOM - .5f, .diffuse = ALPHA_TINT, .u = 0, .v = 1 },
        { .x = ALPHA_LEFT - .5f, .y = ALPHA_BOTTOM - .5f, .diffuse = ALPHA_TINT, .u = 0, .v = 1 },
        { .x = ALPHA_RIGHT - .5f, .y = ALPHA_TOP - .5f, .diffuse = ALPHA_TINT, .u = 1, .v = 0 },
        { .x = ALPHA_RIGHT - .5f, .y = ALPHA_BOTTOM - .5f, .diffuse = ALPHA_TINT, .u = 1, .v = 1 }
    };
    const vn_d3d_vertex layer[] = {
        { .x = 39.5f, .y = 31.5f, .diffuse = (48UL << 24) | ALPHA_LAYER_RGB },
        { .x = 103.5f, .y = 31.5f, .diffuse = (208UL << 24) | ALPHA_LAYER_RGB },
        { .x = 39.5f, .y = 95.5f, .diffuse = (112UL << 24) | ALPHA_LAYER_RGB }
    };
    unsigned texture_base = vn_d3d_texture_offset(pitch, ALPHA_HEIGHT);
    unsigned x, y;
    FILE *file;
    size_t written;
    rdv_result result;

    memset(vram, 0, sizeof(vram));
    rdv_risc_init(&risc, RDV_CHIP_V2200, &memory);
    for (y = 0; y < ALPHA_TEX_SIDE; ++y)
        for (x = 0; x < ALPHA_TEX_SIDE; ++x)
            if (rdv_memory_write(&memory, texture_base + y * batch.texture_pitch + x * 2, 2,
                                 alpha_texel(x, y, pass == ALPHA_MASK)) != RDV_OK)
                return 0;
    for (y = 0; y < ALPHA_HEIGHT; ++y)
        for (x = 0; x < ALPHA_WIDTH; ++x)
            if (rdv_memory_write(&memory, VN_FIRST_SURFACE + y * pitch + x * 2, 2,
                                 alpha_background((int) x, (int) y)) != RDV_OK)
                return 0;

    result = rvux_d3d_raster(&risc, true, &batch, panel, 6);
    if (result == RDV_OK && pass == ALPHA_LAYERS)
        result = rvux_d3d_raster(&risc, true, &overlay, layer, 3);
    if (result != RDV_OK) {
        fprintf(stderr, "RVUX alpha pass %d failed (%d)\n", (int) pass, (int) result);
        return 0;
    }
    for (y = 0; y < ALPHA_HEIGHT; ++y) {
        for (x = 0; x < ALPHA_WIDTH; ++x) {
            uint32_t pixel = 0;
            unsigned short expected = alpha_expected(pass, (int) x, (int) y);

            if (rdv_memory_read(&memory, VN_FIRST_SURFACE + y * pitch + x * 2, 2, &pixel) != RDV_OK
                || pixel != expected) {
                fprintf(stderr, "RVUX alpha pass %d (%u,%u): %04x expected %04x\n",
                        (int) pass, x, y, (unsigned) pixel, (unsigned) expected);
                return 0;
            }
            framebuffer[y][x] = (unsigned short) pixel;
        }
    }
    file = fopen(path, "wb");
    if (!file)
        return 0;
    written = fwrite(framebuffer, 1, sizeof(framebuffer), file);
    return fclose(file) == 0 && written == sizeof(framebuffer);
}

int
main(void)
{
    if (!check_scene(ALPHA_OPAQUE, "OPAQUE.RAW") || !check_scene(ALPHA_GRADIENT, "ALPHA4.RAW")
        || !check_scene(ALPHA_MASK, "MASK1.RAW") || !check_scene(ALPHA_LAYERS, "LAYERS.RAW")
        || !check_scene(ALPHA_MODULATE, "MODULATE.RAW"))
        return 1;
    puts("Standalone RVUX V2200 alpha blending matched all five RGB565 scenes.");
    return 0;
}
