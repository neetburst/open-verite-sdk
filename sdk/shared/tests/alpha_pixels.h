/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_ALPHA_PIXELS_H
#define OPENVERITE_ALPHA_PIXELS_H

enum {
    ALPHA_WIDTH = 128, ALPHA_HEIGHT = 96, ALPHA_TEX_SIDE = 16,
    ALPHA_LEFT = 24, ALPHA_TOP = 16, ALPHA_RIGHT = 104, ALPHA_BOTTOM = 80
};

enum alpha_pass { ALPHA_OPAQUE, ALPHA_GRADIENT, ALPHA_MASK, ALPHA_LAYERS, ALPHA_MODULATE };

#define ALPHA_TINT       0x80d090ffUL
#define ALPHA_LAYER_RGB  0x0020e5f5UL

static unsigned short
alpha_background(int x, int y)
{
    return ((x >> 4) ^ (y >> 4)) & 1 ? 0x2a88 : 0x18e4;
}

static unsigned short
alpha_texel(unsigned x, unsigned y, int mask)
{
    int dx = 2 * (int) x - 15;
    int dy = 2 * (int) y - 15;
    unsigned radius = (unsigned) (dx * dx + dy * dy);
    unsigned a;
    unsigned green = 4 + (x + y) / 3;
    unsigned blue = 2 + (x ^ y) / 2;

    if (mask)
        return (unsigned short) ((radius <= 200 ? 0x8000 : 0) | 0x7c00
                                 | ((green * 31 + 7) / 15 << 5) | ((blue * 31 + 7) / 15));
    if (radius <= 72)
        a = 15;
    else if (radius <= 132)
        a = 12;
    else if (radius <= 200)
        a = 8;
    else if (radius <= 256)
        a = 4;
    else if (radius <= 320)
        a = 1;
    else
        a = 0;
    return (unsigned short) ((a << 12) | 0x0f00 | (green << 4) | blue);
}

static unsigned
over_channel(unsigned source, unsigned background, unsigned a)
{
    return (a * source + (255 - a) * background + 127) / 255;
}

static unsigned short
source_over(unsigned short dest, unsigned r, unsigned g, unsigned b, unsigned a)
{
    unsigned dr = (((dest >> 11) & 31u) * 255 + 15) / 31;
    unsigned dg = (((dest >> 5) & 63u) * 255 + 31) / 63;
    unsigned db = ((dest & 31u) * 255 + 15) / 31;

    return (unsigned short) ((over_channel(r, dr, a) / 8 << 11)
                             | (over_channel(g, dg, a) / 4 << 5) | (over_channel(b, db, a) / 8));
}

static unsigned short
alpha_expected(enum alpha_pass pass, int x, int y)
{
    unsigned short color = alpha_background(x, y);

    if (x >= ALPHA_LEFT && x < ALPHA_RIGHT && y >= ALPHA_TOP && y < ALPHA_BOTTOM) {
        unsigned texel = alpha_texel((unsigned) (x - ALPHA_LEFT) / 5,
                                    (unsigned) (y - ALPHA_TOP) / 4, pass == ALPHA_MASK);
        unsigned r, g, b, a;

        if (pass == ALPHA_MASK) {
            r = (((texel >> 10) & 31u) * 255 + 15) / 31;
            g = (((texel >> 5) & 31u) * 255 + 15) / 31;
            b = ((texel & 31u) * 255 + 15) / 31;
            a = texel & 0x8000u ? 255 : 0;
        } else {
            r = ((texel >> 8) & 15u) * 17;
            g = ((texel >> 4) & 15u) * 17;
            b = (texel & 15u) * 17;
            a = pass == ALPHA_OPAQUE ? 255 : (texel >> 12) * 17;
        }
        if (pass == ALPHA_MODULATE) {
            r = (r * 208 + 127) / 255;
            g = (g * 144 + 127) / 255;
            a = (a * 128 + 127) / 255;
        }
        color = source_over(color, r, g, b, a);
    }

    if (pass == ALPHA_LAYERS && x >= 40 && y >= 32 && x + y < 135) {
        /* Constant RGB, vertex alpha 48, 208, 112 on 64-pixel legs. */
        unsigned a = 48 + (160 * (2 * (x - 40) + 1) + 64 * (2 * (y - 32) + 1)) / 128;
        color = source_over(color, 32, 229, 245, a);
    }
    return color;
}

#endif
