/* SPDX-License-Identifier: MIT */
/* Link with the standalone RVUX native host and rdv2x libraries for this test. */
#include <stdio.h>
#include <string.h>

#include "d3d_raster.h"
#include "rdv2x/seed_rom.h"
#include "depth_pixels.h"

static unsigned char vram[2 * 1024 * 1024];
static unsigned short color_pixels[SCENE_HEIGHT][SCENE_WIDTH];
static unsigned short depth_pixels[SCENE_HEIGHT][SCENE_WIDTH];
static rdv_risc risc;
static uint32_t seeds[RDV_SEED_ROM_WORDS];

static int
snapshot(const char *path, const void *pixels, size_t bytes)
{
    FILE *file = fopen(path, "wb");
    size_t written;

    if (!file)
        return 0;
    written = fwrite(pixels, 1, bytes, file);
    return fclose(file) == 0 && written == bytes;
}

static int
run_scene(enum scene_pass pass, int reverse, const char *tag)
{
    rdv_memory memory = { .local = vram, .local_bytes = sizeof(vram) };
    vn_d3d_batch mapping = {
        .width = SCENE_WIDTH, .height = SCENE_HEIGHT, .pitch = vn_d3d_pitch(SCENE_WIDTH * 2),
        .texture_width = SCENE_TEX_SIDE, .texture_height = SCENE_TEX_SIDE,
        .texture_pitch = vn_d3d_pitch(SCENE_TEX_SIDE * 2), .texture_format = VN_D3D_RGB565,
        .flags = VN_D3D_ZWRITE | (pass != SCENE_AFFINE ? VN_D3D_PERSPECTIVE : 0),
        .depth_compare = 1
    };
    vn_d3d_batch solid = {
        .width = SCENE_WIDTH, .height = SCENE_HEIGHT, .pitch = mapping.pitch,
        .flags = VN_D3D_ZWRITE | VN_D3D_FLAT, .depth_compare = 1
    };
    const float uv = SCENE_UV_OFFSET / 65536.0f;
    /* The RVUX transformed API samples integer centers; the SDK uses +.5. */
    const vn_d3d_vertex textured[] = {
        { .x = 17.5f, .y = 15.5f, .z = 0.25f, .rhw = 1.0f, .u = uv, .v = uv },
        { .x = 81.5f, .y = 15.5f, .z = 0.75f, .rhw = 0.25f, .u = uv + 2, .v = uv },
        { .x = 17.5f, .y = 79.5f, .z = 0.25f, .rhw = 0.5f, .u = uv, .v = uv + 2 }
    };
    const vn_d3d_vertex marker[] = {
        { .x = 35.5f, .y = 23.5f, .z = 0.5f, .rhw = 1, .diffuse = 0xffffa000u },
        { .x = 99.5f, .y = 55.5f, .z = 0.5f, .rhw = 1, .diffuse = 0xffffa000u },
        { .x = 35.5f, .y = 87.5f, .z = 0.5f, .rhw = 1, .diffuse = 0xffffa000u }
    };
    unsigned texture_base = vn_d3d_texture_offset(mapping.pitch, mapping.height);
    unsigned depth_base = vn_d3d_depth_offset(mapping.pitch, mapping.height);
    unsigned x, y, mismatches = 0;
    rdv_result result = RDV_OK;

    memset(vram, 0, sizeof(vram));
    rdv_risc_init(&risc, RDV_CHIP_V2200, &memory);
    if (rdv_risc_bind_v2200_seed_rom(&risc, seeds, RDV_SEED_ROM_WORDS) != RDV_OK)
        return 0;
    for (y = 0; y < SCENE_TEX_SIDE; ++y)
        for (x = 0; x < SCENE_TEX_SIDE; ++x)
            if (rdv_memory_write(&memory, texture_base + y * mapping.texture_pitch + x * 2,
                                 2, scene_texel(x, y)) != RDV_OK)
                return 0;
    for (y = 0; y < SCENE_HEIGHT; ++y) {
        for (x = 0; x < SCENE_WIDTH; ++x) {
            unsigned offset = y * mapping.pitch + x * 2;
            if (rdv_memory_write(&memory, VN_FIRST_SURFACE + offset, 2, SCENE_BACKGROUND) != RDV_OK
                || rdv_memory_write(&memory, depth_base + offset, 2, SCENE_FAR_Z) != RDV_OK)
                return 0;
        }
    }

    if (reverse)
        result = rvux_d3d_raster(&risc, true, &solid, marker, 3);
    if (result == RDV_OK)
        result = rvux_d3d_raster(&risc, true, &mapping, textured, 3);
    if (result == RDV_OK && pass == SCENE_COMPOSITE && !reverse)
        result = rvux_d3d_raster(&risc, true, &solid, marker, 3);
    if (result != RDV_OK) {
        fprintf(stderr, "RVUX V2200 pass %d failed to draw (%d)\n", (int) pass, (int) result);
        return 0;
    }
    for (y = 0; y < SCENE_HEIGHT; ++y) {
        for (x = 0; x < SCENE_WIDTH; ++x) {
            uint32_t color, z;
            unsigned offset = y * mapping.pitch + x * 2;
            unsigned want_color = scene_expected_color(pass, (int) x, (int) y);
            unsigned want_z = scene_expected_depth(pass, (int) x, (int) y);

            if (rdv_memory_read(&memory, VN_FIRST_SURFACE + offset, 2, &color) != RDV_OK
                || rdv_memory_read(&memory, depth_base + offset, 2, &z) != RDV_OK)
                return 0;
            if (color != want_color || z != want_z) {
                if (mismatches < 8)
                    fprintf(stderr, "RVUX V2200 pass %d (%u,%u) color %04x/%04x Z %04x/%04x\n",
                            (int) pass, x, y, (unsigned) color, want_color, (unsigned) z, want_z);
                ++mismatches;
            }
            color_pixels[y][x] = (unsigned short) color;
            depth_pixels[y][x] = (unsigned short) z;
        }
    }
    if (mismatches) {
        fprintf(stderr, "RVUX V2200 pass %d mismatches: %u\n", (int) pass, mismatches);
        return 0;
    }
    if (tag) {
        char path[40];

        snprintf(path, sizeof(path), "%s.rgb565", tag);
        if (!snapshot(path, color_pixels, sizeof(color_pixels)))
            return 0;
        snprintf(path, sizeof(path), "%s.z16", tag);
        if (!snapshot(path, depth_pixels, sizeof(depth_pixels)))
            return 0;
    }
    return 1;
}

int
main(void)
{
    if (!run_scene(SCENE_AFFINE, 0, "AFFINE")
        || !run_scene(SCENE_PERSPECTIVE, 0, "PERSP")
        || !run_scene(SCENE_COMPOSITE, 0, "OCCLUDE")
        || !run_scene(SCENE_COMPOSITE, 1, NULL))
        return 1;
    puts("Standalone RVUX perspective RGB565 and Z16 scenes passed.");
    return 0;
}
