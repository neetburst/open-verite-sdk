/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_PRIMITIVE_H
#define OPENVERITE_PRIMITIVE_H

#include <openverite/raster.h>

typedef struct {
    ov_point points[3];
    ov_point uv[3];
    unsigned rgb[3];
    int alpha[3], fog[3];
    unsigned q[3], z[3];
    int shaded;
    int has_uv;
    int has_q;
    int has_z;
    int has_alpha;
    int has_fog;
} ov_triangle;

enum {
    OV_CLAMP_U = 1,
    OV_CLAMP_V = 2
};

typedef struct {
    const unsigned short *pixels;
    unsigned width, height, clamp;
    unsigned format, function;
    const unsigned short *palette;
    int packed_8bit;
} ov_texture;

enum {
    OV_RGB332 = 1, OV_I8 = 2, OV_A8 = 3, OV_RGB565 = 4, OV_ARGB4444 = 5, OV_ARGB1555 = 6
};

enum {
    OV_TEX_NONE, OV_TEX_REPLACE, OV_TEX_DECAL, OV_TEX_MODULATE
};

enum {
    OV_BLEND_OTHER_COLOR, OV_BLEND_OTHER_COLOR_INV,
    OV_BLEND_SRC_ALPHA, OV_BLEND_SRC_ALPHA_INV, OV_BLEND_DST_ALPHA, OV_BLEND_DST_ALPHA_INV,
    OV_BLEND_ZERO, OV_BLEND_ONE, OV_BLEND_SRC_ALPHA_SAT, OV_BLEND_SRC_ALPHA_SAT_INV
};

enum ov_render_setting {
    OV_SCISSOR_X, OV_SCISSOR_Y, OV_FILTER, OV_CHROMA_ENABLE, OV_CHROMA_COLOR, OV_CHROMA_MASK,
    OV_FOG_ENABLE, OV_FOG_COLOR, OV_FOG_FACTOR, OV_DITHER_ENABLE, OV_DITHER_OFFSET,
    OV_ALPHA_REJECT, OV_ALPHA_THRESHOLD, OV_ALU_MODE, OV_PLANE_MASK, OV_BACKGROUND_COLOR,
    OV_DST_COLOR, OV_DST_READ_DISABLE, OV_DST_BGR, OV_SRC_BGR, OV_SRC_NO_PAD, OV_SWAP_UV,
    OV_U_OFFSET, OV_V_OFFSET, OV_U_MULTIPLIER, OV_V_MULTIPLIER, OV_U_MASK, OV_V_MASK,
    OV_DRAW_U, OV_DRAW_V, OV_Z_SCISSOR, OV_YUV_TO_RGB,
    OV_PATTERN, OV_PATTERN_LENGTH, OV_PATTERN_ENABLE, OV_PATTERN_OPAQUE, OV_PATTERN_OFFSET,
    OV_RENDER_SETTING_COUNT
};

typedef struct {
    unsigned foreground, format, blend, src_factor, dst_factor;
    unsigned render[OV_RENDER_SETTING_COUNT];
} ov_color_state;

enum {
    OV_Z_ALWAYS, OV_Z_LT, OV_Z_EQ, OV_Z_LE, OV_Z_GT, OV_Z_NE, OV_Z_GE
};

typedef struct {
    unsigned short *pixels;
    unsigned pitch, mode, write, constant;
} ov_depth;

typedef struct {
    unsigned clamp, chromakey, chroma_color, chroma_mask;
} ov_texture_binding;

typedef struct {
    unsigned dst_x, dst_y, src_x, src_y, width, height, alu;
} ov_blit;

typedef struct {
    unsigned x, y, width, height, u_offset, v_offset;
    const void *coordinates;
} ov_warp;

typedef struct {
    ov_warp rectangle;
    unsigned u_end, v_end;
} ov_composite;

typedef void (*ov_sprite_write)(void *context, unsigned offset, const unsigned char *data, unsigned bytes);
int ov_sprite_walk(const void *stream, unsigned bytes, unsigned base, unsigned capacity,
                   ov_sprite_write write, void *context);

unsigned ov_vertex_bytes(unsigned type);
int ov_vertex_q_offset(unsigned type);
void ov_q_normalize(unsigned *a, unsigned *b, unsigned *c);
int ov_triangle_from_vertices(ov_triangle *triangle, unsigned type,
                              const void *a, const void *b, const void *c);
int ov_rectangle_from_vertex(ov_triangle triangles[2], unsigned type,
                             const void *vertex, int width, int height);
/* Returns 2 for an empty scanline and 0 for an invalid pair. */
int ov_span_from_vertices(ov_triangle triangles[2], unsigned type, const void *start, const void *delta);
int ov_triangle_from_stream(ov_triangle *triangle, unsigned type,
                            const void *vertices, unsigned index, int fan);
int ov_triangle_valid(const ov_triangle *triangle);
int ov_signed_word(unsigned word);
int ov_color_format_valid(unsigned format);
unsigned ov_color_bytes(unsigned format);
unsigned ov_unpack_color(unsigned word, unsigned format);
unsigned ov_sample_color(unsigned word, unsigned format, const unsigned *render);
unsigned short ov_pack_color(unsigned argb, unsigned format);
unsigned ov_alu_value(unsigned mode, unsigned source, unsigned destination);
unsigned short ov_color_write_pixel(const ov_color_state *color, unsigned src, unsigned short dst,
                                     unsigned x, unsigned y);
void ov_color_state_reset(ov_color_state *color);
void ov_color_bind_texture(ov_color_state *color, const ov_texture_binding *binding);
unsigned ov_rgb_from_bgr(unsigned bgr);
unsigned ov_alpha_fixed(int value);
int ov_texture_size_valid(unsigned width, unsigned height);
unsigned ov_upload_span(unsigned width, unsigned height, unsigned pitch, unsigned pixel_bytes);
void ov_copy_texture(unsigned short *dst, unsigned dst_pitch, const void *src,
                     unsigned src_pitch, unsigned width, unsigned height, unsigned pixel_bytes);
void ov_write_pixel_row(void *destination, const unsigned short *source, unsigned width, unsigned pixel_bytes);
void ov_pack_nibbles(void *destination, const unsigned short *source, unsigned width);
void ov_unpack_nibbles(unsigned short *destination, const void *source, unsigned width);
void ov_blit_plane(unsigned short *pixels, unsigned width, unsigned height, const ov_blit *blit);

/* Pitch is in pixels. Vertex coordinates are signed 16.16. */
void ov_draw_triangle(unsigned short *pixels, unsigned width, unsigned height,
                      unsigned pitch, const ov_triangle *triangle, const ov_color_state *color,
                      const ov_texture *texture, const ov_depth *depth);
/* The first two vertices carry the segment endpoints. A dot repeats its vertex. */
void ov_draw_segment(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                     const ov_triangle *segment, const ov_color_state *color,
                     const ov_texture *texture, const ov_depth *depth, int last_pixel, int antialias);

void ov_draw_warp(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                  const ov_warp *warp, const ov_color_state *color,
                  const ov_texture *texture, const ov_depth *depth);

void ov_draw_composite(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                       const ov_composite *blit, const ov_color_state *color,
                       const ov_texture *texture, const ov_depth *depth);
void ov_draw_particles(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                       const void *data, unsigned count, const ov_color_state *color,
                       const ov_texture *texture, const ov_depth *depth);
void ov_draw_qspans(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                    const void *data, unsigned count, const ov_color_state *color,
                    const ov_texture *texture, const ov_depth *depth);

#endif
