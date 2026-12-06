/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_TRIANGLE_PIXELS_H
#define OPENVERITE_TRIANGLE_PIXELS_H

enum test_frame {
    FRAME_ZERO,
    FRAME_RED_TRIANGLE,
    FRAME_REVERSED,
    FRAME_BLUE,
    FRAME_STRIP,
    FRAME_FAN,
    FRAME_GOURAUD
};

static unsigned short
expected_pixel(enum test_frame frame, int x, int y)
{
    int in_triangle = x >= 2 && y >= 2 && x + y < 11;
    int in_square = x >= 2 && y >= 2 && x < 10 && y < 10;

    switch (frame) {
        case FRAME_ZERO:
            return 0;
        case FRAME_RED_TRIANGLE:
            return in_triangle ? 0xf800 : 0x001f;
        case FRAME_REVERSED:
            return x >= 3 && y >= 3 && x + y < 11 ? 0xf800 : 0x07e0;
        case FRAME_BLUE:
            return 0x001f;
        case FRAME_STRIP:
            return in_square ? 0xffe0 : 0x001f;
        case FRAME_FAN:
            return in_square ? 0xf81f : 0x001f;
        case FRAME_GOURAUD:
            if (in_triangle) {
                /* The three exact weights at the pixel center have denominator 16. */
                unsigned red   = (255 * (22 - 2 * (x + y)) + 8) / 16;
                unsigned green = (255 * (2 * x - 3) + 8) / 16;
                unsigned blue  = (255 * (2 * y - 3) + 8) / 16;
                return (unsigned short) ((red / 8) * 2048 + (green / 4) * 32 + blue / 8);
            }
            return 0x001f;
    }
    return 0;
}

#endif
