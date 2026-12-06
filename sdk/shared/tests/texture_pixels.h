/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_TEXTURE_PIXELS_H
#define OPENVERITE_TEXTURE_PIXELS_H

enum {
    TEST_TEXTURE_SIDE = 4,
    TEST_FRAME_SIDE = 12,
    TEST_BACKGROUND = 0x3186
};

static unsigned short
texture_texel(unsigned x, unsigned y, int second)
{
    unsigned pixel = ((x * 7 + 1) << 11) | ((y * 13 + 2) << 5) | (x + y * 4 + 1);

    return (unsigned short) (second ? pixel ^ 0xffffu : pixel);
}

static unsigned short
texture_expected(int x, int y, int second)
{
    int u = x - 4;
    int v = y - 4;

    if (x < 2 || y < 2 || x + y >= 11)
        return TEST_BACKGROUND;
    /* With U,V from -1/2 to 3/2, floor(4*U) = x-4 at the pixel center. */
    if (second) {
        if (u < 0)
            u = 0;
        if (u >= TEST_TEXTURE_SIDE)
            u = TEST_TEXTURE_SIDE - 1;
    }
    return texture_texel((unsigned) u & 3u, (unsigned) v & 3u, second);
}

#endif
