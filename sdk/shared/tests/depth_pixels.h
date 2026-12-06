/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_DEPTH_PIXELS_H
#define OPENVERITE_DEPTH_PIXELS_H

enum {
    SCENE_WIDTH = 128, SCENE_HEIGHT = 96, SCENE_TEX_SIDE = 16,
    SCENE_BACKGROUND = 0x18e4, SCENE_FOREGROUND = 0xfd00,
    SCENE_FAR_Z = 0xffff, SCENE_MIDDLE_Z = 0x7fff,
    SCENE_UV_OFFSET = 1536
};

enum scene_pass { SCENE_AFFINE, SCENE_PERSPECTIVE, SCENE_COMPOSITE };

static unsigned short
scene_texel(unsigned x, unsigned y)
{
    if (!(x & 3u) || !(y & 3u))
        return 0x45fc;
    return ((x >> 2) ^ (y >> 2)) & 1u ? 0x29b4 : 0x9629;
}

static int
scene_textured(int x, int y)
{
    return x >= 18 && y >= 16 && x + y < 97;
}

static int
scene_solid(int x, int y)
{
    return x >= 36 && x < 100 && 2 * y >= x + 12 && 2 * y <= 210 - x;
}

static unsigned short
scene_texture_depth(int x)
{
    /* z = 65535 * (1/4 + (x + .5 - 18)/128). */
    return (unsigned short) ((65535UL * (64 + 2 * (x - 18) + 1)) / 256);
}

static unsigned short
scene_expected_depth(enum scene_pass pass, int x, int y)
{
    unsigned short z = scene_textured(x, y) ? scene_texture_depth(x) : SCENE_FAR_Z;

    if (pass == SCENE_COMPOSITE && scene_solid(x, y) && SCENE_MIDDLE_Z < z)
        z = SCENE_MIDDLE_Z;
    return z;
}

static unsigned short
scene_expected_color(enum scene_pass pass, int x, int y)
{
    int ax, ay, a, denominator;
    unsigned u, v;

    if (pass == SCENE_COMPOSITE && scene_solid(x, y)
        && (!scene_textured(x, y) || SCENE_MIDDLE_Z < scene_texture_depth(x)))
        return SCENE_FOREGROUND;
    if (!scene_textured(x, y))
        return SCENE_BACKGROUND;

    /* For the 64-pixel legs, the barycentric weights are exact fractions
       with denominator 128. For perspective, Q ratios are 4:1:2. */
    ax = 2 * (x - 18) + 1;
    ay = 2 * (y - 16) + 1;
    a = 128 - ax - ay;
    denominator = 128;
    if (pass != SCENE_AFFINE) {
        ay *= 2;
        denominator = 4 * a + ax + ay;
    }
    u = (unsigned) (((unsigned long) SCENE_UV_OFFSET * denominator + 131072UL * ax)
                    * SCENE_TEX_SIDE / (65536UL * denominator));
    v = (unsigned) (((unsigned long) SCENE_UV_OFFSET * denominator + 131072UL * ay)
                    * SCENE_TEX_SIDE / (65536UL * denominator));
    return scene_texel(u & (SCENE_TEX_SIDE - 1), v & (SCENE_TEX_SIDE - 1));
}

#endif
