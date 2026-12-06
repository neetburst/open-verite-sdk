/* SPDX-License-Identifier: MIT */
#ifndef OPENSPEEDY3D_VERTEX_H
#define OPENSPEEDY3D_VERTEX_H

#include <spd3d/spd3d.h>

#define V_FIFO_IXYUVQ       4
#define V_FIFO_FXYUVQ       5
#define V_FIFO_RGBFXY       7
#define V_FIFO_RGBXYZ       8
#define V_FIFO_IFXYUVQ      9
#define V_FIFO_IXYZUVQ     10
#define V_FIFO_RGBAFXYUVQ  11
#define V_FIFO_RGBAXYZUVQ  12
#define V_FIFO_CFXY        13
#define V_FIFO_CXYZ        14
#define V_FIFO_CAFXYUVQ    15
#define V_FIFO_CAXYZUVQ    16
#define V_FIFO_KAFXYUVQ    19
#define V_FIFO_IXYZUV      21
#define V_FIFO_RGBAFXYZUVQ 22
#define V_FIFO_CAFXYZUVQ   23
#define V_FIFO_KAFXYZUVQ   24
#define V_FIFO_KXYUVQ      25

typedef struct { v_s32 i, x, y, u, v; v_u32 q; } v_ixyuvq;
typedef struct { v_s32 f, x, y, u, v; v_u32 q; } v_fxyuvq;
typedef struct { v_s32 r, g, b, f, x, y; } v_rgbfxy;
typedef struct { v_s32 r, g, b, x, y, z; } v_rgbxyz;
typedef struct { v_s32 i, f, x, y, u, v; v_u32 q; } v_ifxyuvq;
typedef struct { v_s32 i, x, y, z, u, v; v_u32 q; } v_ixyzuvq;
typedef struct { v_s32 r, g, b, a, f, x, y, u, v; v_u32 q; } v_rgbafxyuvq;
typedef struct { v_s32 r, g, b, a, x, y, z, u, v; v_u32 q; } v_rgbaxyzuvq;
typedef struct { v_u32 bgr; v_s32 f, x, y; } v_cfxy;
typedef struct { v_u32 bgr; v_s32 x, y, z; } v_cxyz;
typedef struct { v_u32 bgr; v_s32 a, f, x, y, u, v; v_u32 q; } v_cafxyuvq;
typedef struct { v_u32 bgr; v_s32 a, x, y, z, u, v; v_u32 q; } v_caxyzuvq;
typedef struct { v_u32 rgb; v_s32 a, f, x, y, u, v; v_u32 q; } v_kafxyuvq;
typedef struct { v_s32 i, x, y, z, u, v; } v_ixyzuv;
typedef struct { v_s32 r, g, b, a, f, x, y, z, u, v; v_u32 q; } v_rgbafxyzuvq;
typedef struct { v_u32 bgr; v_s32 a, f, x, y, z, u, v; v_u32 q; } v_cafxyzuvq;
typedef struct { v_u32 rgb; v_s32 a, f, x, y, z, u, v; v_u32 q; } v_kafxyzuvq;
typedef struct { v_u32 rgb; v_s32 x, y, u, v; v_u32 q; } v_kxyuvq;

#endif
