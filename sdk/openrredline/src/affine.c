/* SPDX-License-Identifier: MIT */
#include <limits.h>

#include "commands.h"

static int
ceil_fixed(long long value)
{
    return (int) (value / 65536 + (value % 65536 > 0));
}

int
rr_affine_triangles(ov_triangle triangles[2], const v_u32 words[10])
{
    v_xyuv vertices[4];
    int x0 = ov_signed_word((unsigned) words[0]), y0 = ov_signed_word((unsigned) words[1]);
    int w = ov_signed_word((unsigned) words[4]), h = ov_signed_word((unsigned) words[5]);
    int left = ceil_fixed(x0), right = ceil_fixed((long long) x0 + w);
    int top = ceil_fixed(y0), bottom = ceil_fixed((long long) y0 + h);
    unsigned i;

    if (w < 0 || h < 0 || left < -OV_RASTER_PIXEL_LIMIT
        || right > OV_RASTER_PIXEL_LIMIT || top < -OV_RASTER_PIXEL_LIMIT || bottom > OV_RASTER_PIXEL_LIMIT)
        return 0;
    if (left == right || top == bottom)
        return 2;
    for (i = 0; i < 4; ++i) {
        int col = i & 1 ? right : left, row = i & 2 ? bottom : top;
        double dx = (col - (double) x0 / 65536 - 0.5) / 256;
        double dy = (row - (double) y0 / 65536 - 0.5) / 256;
        double tu = ov_signed_word((unsigned) words[2]) + dx * ov_signed_word((unsigned) words[6])
                    + dy * ov_signed_word((unsigned) words[8]);
        double tv = ov_signed_word((unsigned) words[3]) + dx * ov_signed_word((unsigned) words[7])
                    + dy * ov_signed_word((unsigned) words[9]);
        if (tu < INT_MIN || tu > INT_MAX || tv < INT_MIN || tv > INT_MAX)
            return 0;
        vertices[i].x = col * 65536;
        vertices[i].y = row * 65536;
        vertices[i].u = (v_s32) tu;
        vertices[i].v = (v_s32) tv;
    }
    if (!ov_triangle_from_vertices(&triangles[0], V_FIFO_XYUV, &vertices[0], &vertices[1], &vertices[3])
        || !ov_triangle_from_vertices(&triangles[1], V_FIFO_XYUV, &vertices[0], &vertices[3], &vertices[2]))
        return 0;
    return 1;
}
