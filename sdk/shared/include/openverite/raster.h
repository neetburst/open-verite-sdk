/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_RASTER_H
#define OPENVERITE_RASTER_H

#define OV_RASTER_PIXEL_LIMIT 8192
#define OV_RASTER_COORD_LIMIT (OV_RASTER_PIXEL_LIMIT * 65536)

typedef struct {
    int x;
    int y;
} ov_point;

unsigned short ov_argb_to_rgb565(unsigned argb);

#endif
