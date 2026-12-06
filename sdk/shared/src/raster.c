/* SPDX-License-Identifier: MIT */
#include <limits.h>

#include <openverite/primitive.h>

#if INT_MAX != 2147483647 || USHRT_MAX != 65535
#error The OpenVerite rasterizer requires 32-bit int and 16-bit short.
#endif

#ifdef __WATCOMC__
typedef __int64 ov_edge_value;
#else
typedef long long ov_edge_value;
#endif

enum {
    OV_FIXED_ONE  = 65536,
    OV_FIXED_HALF = OV_FIXED_ONE / 2
};

typedef struct {
    ov_edge_value row;
    ov_edge_value step_x;
    ov_edge_value step_y;
    int bias;
} ov_edge;

unsigned short
ov_argb_to_rgb565(unsigned argb)
{
    unsigned red   = (argb >> 19) & 31u;
    unsigned green = (argb >> 10) & 63u;
    unsigned blue  = (argb >> 3) & 31u;

    return (unsigned short) ((red << 11) | (green << 5) | blue);
}

static ov_edge_value
edge_at(ov_point a, ov_point b, ov_point sample)
{
    return (ov_edge_value) (b.x - a.x) * (sample.y - a.y)
           - (ov_edge_value) (b.y - a.y) * (sample.x - a.x);
}

static void
start_edge(ov_edge *edge, ov_point a, ov_point b, ov_point first_sample)
{
    int dx = b.x - a.x;
    int dy = b.y - a.y;

    edge->row = edge_at(a, b, first_sample);
    edge->step_x = -(ov_edge_value) dy * OV_FIXED_ONE;
    edge->step_y = (ov_edge_value) dx * OV_FIXED_ONE;

    /* With screen Y increasing downward, upward and rightward horizontal
       edges own their boundary pixels. Bias the other edges to exclude ties. */
    edge->bias = dy > 0 || (dy == 0 && dx < 0);
    edge->row -= edge->bias;
}

static unsigned
clip_bound(int coordinate, unsigned limit, unsigned rounding)
{
    unsigned pixel;

    if (coordinate <= 0)
        return 0;
    pixel = ((unsigned) coordinate + rounding) / OV_FIXED_ONE;
    return pixel < limit ? pixel : limit;
}

static unsigned
interpolate_channel(const unsigned rgb[3], unsigned shift, double w0, double w1, double w2)
{
    return (unsigned) (w0 * ((rgb[0] >> shift) & 255u)
                      + w1 * ((rgb[1] >> shift) & 255u)
                      + w2 * ((rgb[2] >> shift) & 255u) + 0.5);
}

static unsigned
bounded_texel(ov_edge_value index, unsigned size, unsigned mask, unsigned clamp)
{
    if (!clamp && mask == UINT_MAX && (size & (size - 1))) {
        /* The input coordinates are interpolated signed words plus a fixed-point offset. */
        int wrapped = index < 0 ? -(int) ((unsigned) -index % size) : (int) ((unsigned) index % size);

        return (unsigned) (wrapped < 0 ? wrapped + (int) size : wrapped);
    }
    if (mask >= size)
        mask = size - 1;
    if (!clamp)
        return (unsigned) index & mask;
    if (index < 0)
        return 0;
    if (index > mask)
        return mask;
    return (unsigned) index;
}

static ov_edge_value
floor_coordinate(double coordinate)
{
    ov_edge_value rounded = (ov_edge_value) coordinate;
    return coordinate < rounded ? rounded - 1 : rounded;
}

static void
scissor_bounds(unsigned encoded, unsigned *lower, unsigned *upper)
{
    unsigned first = encoded >> 16;
    unsigned last = encoded & 0xffffu;

    if (first < 0x8000u && first > *lower)
        *lower = first;
    if (last < *upper)
        *upper = last;
}

static unsigned
expand(unsigned channel, unsigned max)
{
    return (channel * 255u + max / 2) / max;
}

static unsigned
dither_channel(unsigned color, unsigned threshold, unsigned bits)
{
    unsigned result = color + ((threshold << (8 - bits)) >> 4);
    return result > 255 ? 255 : result;
}

static unsigned
dither_color(unsigned color, unsigned format, unsigned offset, unsigned x, unsigned y)
{
    static const unsigned char threshold[16] = {
        0, 12, 3, 15, 7, 11, 4, 8, 13, 1, 14, 2, 10, 6, 9, 5
    };
    unsigned column = (x + (offset & 3u)) & 3u;
    unsigned row = (y + ((offset >> 4) & 3u)) & 3u;
    unsigned adjustment = threshold[row * 4 + column];
    unsigned r = format == OV_RGB332 ? 3 : format == OV_ARGB4444 ? 4 : 5;
    unsigned g = format == OV_RGB565 ? 6 : r;
    unsigned b = format == OV_RGB332 ? 2 : r;

    return (color & 0xff000000u)
           | (dither_channel((color >> 16) & 255u, adjustment, r) << 16)
           | (dither_channel((color >> 8) & 255u, adjustment, g) << 8)
           | dither_channel(color & 255u, adjustment, b);
}

static unsigned
fog_color(unsigned color, unsigned fog, unsigned factor)
{
    unsigned result = color & 0xff000000u;
    unsigned shift;

    for (shift = 0; shift < 24; shift += 8) {
        unsigned value = ((color >> shift) & 255u) * factor
                         + ((fog >> shift) & 255u) * (255 - factor);
        result |= ((value + 127) / 255) << shift;
    }
    return result;
}

unsigned
ov_unpack_color(unsigned word, unsigned format)
{
    if (format == OV_RGB332)
        return 0xff000000u | (expand((word >> 5) & 7u, 7) << 16)
               | (expand((word >> 2) & 7u, 7) << 8) | expand(word & 3u, 3);
    if (format == OV_A8)
        return ((word & 255u) << 24) | 0xffffffu;
    if (format == OV_I8)
        return 0xff000000u | ((word & 255u) * 0x010101u);
    if (format == OV_ARGB4444)
        return (((word >> 12) & 15u) * 17u << 24) | (((word >> 8) & 15u) * 17u << 16)
               | (((word >> 4) & 15u) * 17u << 8) | ((word & 15u) * 17u);
    if (format == OV_ARGB1555)
        return ((word & 0x8000u) ? 0xff000000u : 0)
               | (expand((word >> 10) & 31u, 31) << 16)
               | (expand((word >> 5) & 31u, 31) << 8) | expand(word & 31u, 31);
    return 0xff000000u | (expand((word >> 11) & 31u, 31) << 16)
           | (expand((word >> 5) & 63u, 63) << 8) | expand(word & 31u, 31);
}

unsigned short
ov_pack_color(unsigned argb, unsigned format)
{
    if (format == OV_RGB332)
        return (unsigned short) (((argb >> 16) & 0xe0u) | ((argb >> 11) & 0x1cu)
                                 | ((argb >> 6) & 3u));
    if (format == OV_A8)
        return (unsigned short) (argb >> 24);
    if (format == OV_I8)
        return (unsigned short) ((argb >> 16) & 255u);
    if (format == OV_ARGB4444)
        return (unsigned short) (((argb >> 16) & 0xf000u) | ((argb >> 12) & 0x0f00u)
                                 | ((argb >> 8) & 0x00f0u) | ((argb >> 4) & 0x000fu));
    if (format == OV_ARGB1555)
        return (unsigned short) (((argb >> 16) & 0x8000u) | ((argb >> 9) & 0x7c00u)
                                 | ((argb >> 6) & 0x03e0u) | ((argb >> 3) & 0x001fu));
    return ov_argb_to_rgb565(argb);
}

static unsigned
blend_factor(unsigned mode, unsigned src, unsigned dst, unsigned opposite, unsigned shift)
{
    unsigned sa = src >> 24;
    unsigned da = dst >> 24;
    unsigned channel = (opposite >> shift) & 255u;

    switch (mode) {
        case OV_BLEND_OTHER_COLOR:   return channel;
        case OV_BLEND_OTHER_COLOR_INV: return 255 - channel;
        case OV_BLEND_SRC_ALPHA:     return sa;
        case OV_BLEND_SRC_ALPHA_INV: return 255 - sa;
        case OV_BLEND_DST_ALPHA:     return da;
        case OV_BLEND_DST_ALPHA_INV: return 255 - da;
        case OV_BLEND_ZERO:          return 0;
        case OV_BLEND_ONE:           return 255;
        case OV_BLEND_SRC_ALPHA_SAT:
        case OV_BLEND_SRC_ALPHA_SAT_INV:
            if (shift == 24)
                channel = 255;
            else
                channel = sa < 255 - da ? sa : 255 - da;
            return mode == OV_BLEND_SRC_ALPHA_SAT ? channel : 255 - channel;
    }
    return 0;
}

static unsigned
mix_pixels(unsigned src, unsigned dst, unsigned src_factor, unsigned dst_factor)
{
    unsigned shift, result = 0;

    for (shift = 0; shift < 32; shift += 8) {
        unsigned s = (src >> shift) & 255u;
        unsigned d = (dst >> shift) & 255u;
        unsigned weighted = s * blend_factor(src_factor, src, dst, dst, shift)
                            + d * blend_factor(dst_factor, src, dst, src, shift);
        unsigned value = (weighted + 127) / 255;
        result |= (value > 255 ? 255 : value) << shift;
    }
    return result;
}

static unsigned
swap_color_channels(unsigned argb)
{
    return (argb & 0xff000000u) | ov_rgb_from_bgr(argb);
}

static unsigned
clamp_byte(int value)
{
    return value < 0 ? 0u : value > 255 ? 255u : (unsigned) value;
}

static unsigned
yuv_to_rgb(unsigned value)
{
    int y = (int) ((value >> 16) & 255u) - 16;
    int cb = (int) ((value >> 8) & 255u) - 128;
    int cr = (int) (value & 255u) - 128;
    unsigned red = clamp_byte((298 * y + 409 * cr + 128) / 256);
    unsigned green = clamp_byte((298 * y - 100 * cb - 208 * cr + 128) / 256);
    unsigned blue = clamp_byte((298 * y + 516 * cb + 128) / 256);

    return (value & 0xff000000u) | (red << 16) | (green << 8) | blue;
}

unsigned short
ov_color_write_pixel(const ov_color_state *color, unsigned src, unsigned short dst,
                     unsigned x, unsigned y)
{
    const unsigned *render = color->render;
    unsigned dest_argb = render[OV_DST_COLOR], active_dst, result;
    unsigned mask = render[OV_PLANE_MASK];

    if (color->blend && !render[OV_DST_READ_DISABLE]) {
        dest_argb = ov_unpack_color(dst, color->format);
        if (render[OV_DST_BGR])
            dest_argb = swap_color_channels(dest_argb);
    }
    if (render[OV_YUV_TO_RGB])
        src = yuv_to_rgb(src);
    else if (color->blend)
        src = mix_pixels(src, dest_argb, color->src_factor, color->dst_factor);
    if (render[OV_DST_BGR])
        src = swap_color_channels(src);
    if (render[OV_DITHER_ENABLE])
        src = dither_color(src, color->format, render[OV_DITHER_OFFSET], x, y);
    result = ov_pack_color(src, color->format);
    if (render[OV_ALU_MODE] != 12) {
        active_dst = dst;
        if (render[OV_DST_READ_DISABLE]) {
            if (render[OV_DST_BGR])
                dest_argb = swap_color_channels(dest_argb);
            active_dst = ov_pack_color(dest_argb, color->format);
        }
        result = ov_alu_value(render[OV_ALU_MODE], result, active_dst);
    }
    if (ov_color_bytes(color->format) == 1)
        mask &= 0xffu;
    return (unsigned short) ((result & mask) | (dst & ~mask));
}

static unsigned
texture_color(unsigned function, unsigned diffuse, unsigned texel)
{
    unsigned shift, result = 0;
    unsigned alpha = texel >> 24;

    if (function == OV_TEX_REPLACE)
        return texel;
    for (shift = 0; shift < 32; shift += 8) {
        unsigned d = (diffuse >> shift) & 255u;
        unsigned t = (texel >> shift) & 255u;
        unsigned product = d * t;

        if (function == OV_TEX_DECAL)
            product = shift == 24 ? d * 255 : d * (255 - alpha) + t * alpha;
        result |= ((product + 127) / 255) << shift;
    }
    return result;
}

static int
depth_passes(unsigned source, unsigned dest, unsigned mode)
{
    switch (mode) {
        case OV_Z_ALWAYS: return 1;
        case OV_Z_LT:     return source < dest;
        case OV_Z_EQ:     return source == dest;
        case OV_Z_LE:     return source <= dest;
        case OV_Z_GT:     return source > dest;
        case OV_Z_NE:     return source != dest;
        case OV_Z_GE:     return source >= dest;
    }
    return 0;
}

unsigned
ov_sample_color(unsigned native, unsigned format, const unsigned *render)
{
    unsigned argb = ov_unpack_color(native, format);

    if (render[OV_CHROMA_ENABLE]
        && !((native ^ render[OV_CHROMA_COLOR]) & render[OV_CHROMA_MASK]
             & (ov_color_bytes(format) == 1 ? 0xffu : 0xffffu)))
        return 0;
    if (render[OV_SRC_NO_PAD]) {
        if (format == OV_RGB332)
            argb &= 0xffe0e0c0u;
        else if (format == OV_RGB565)
            argb &= 0xfff8fcf8u;
        else if (format == OV_ARGB1555)
            argb &= 0xfff8f8f8u;
        else if (format == OV_ARGB4444)
            argb &= 0xf0f0f0f0u;
    }
    return render[OV_SRC_BGR] ? swap_color_channels(argb) : argb;
}

static unsigned
point_texel(const ov_texture *texture, const unsigned *render, unsigned x, unsigned y)
{
    unsigned offset = y * texture->width + x;
    unsigned texel = texture->packed_8bit
        ? (texture->pixels[offset / 2] >> ((offset & 1u) * 8)) & 255u
        : texture->pixels[offset];
    if (texture->palette)
        texel = texture->palette[texel & 15u];
    return ov_sample_color(texel, texture->format, render);
}

static unsigned
lerp_texel(unsigned left, unsigned right, unsigned fraction)
{
    unsigned result = 0, shift;

    for (shift = 0; shift < 32; shift += 8) {
        unsigned left_value = (left >> shift) & 255u;
        unsigned right_value = (right >> shift) & 255u;
        unsigned value = (left_value * (256 - fraction) + right_value * fraction + 128) >> 8;
        result |= value << shift;
    }
    return result;
}

static int
sample_texture(const ov_texture *texture, const unsigned *render, const ov_point uv[3], const double *q,
               double w0, double w1, double w2, unsigned *pixel)
{
    double u, v;
    ov_edge_value u0, v0;
    unsigned tx, ty;

    if (q) {
        double weighted1 = w1 * q[1];
        double weighted2 = w2 * q[2];
        double denominator = w0 * q[0] + weighted1 + weighted2;

        if (denominator <= 0.0)
            return 0;
        w1 = weighted1 / denominator;
        w2 = weighted2 / denominator;
    }
    u = uv[0].x + w1 * ((double) uv[1].x - uv[0].x) + w2 * ((double) uv[2].x - uv[0].x);
    v = uv[0].y + w1 * ((double) uv[1].y - uv[0].y) + w2 * ((double) uv[2].y - uv[0].y);
    u *= render[OV_U_MULTIPLIER] != UINT_MAX ? render[OV_U_MULTIPLIER] / 4294967296.0
                                : (double) texture->width / OV_FIXED_ONE;
    v *= render[OV_V_MULTIPLIER] != UINT_MAX ? render[OV_V_MULTIPLIER] / 4294967296.0
                                : (double) texture->height / OV_FIXED_ONE;
    u += (double) ov_signed_word(render[OV_U_OFFSET]) / OV_FIXED_ONE;
    v += (double) ov_signed_word(render[OV_V_OFFSET]) / OV_FIXED_ONE;
    if (render[OV_SWAP_UV]) {
        double swap = u;
        u = v;
        v = swap;
    }
    u0 = floor_coordinate(u);
    v0 = floor_coordinate(v);
    tx = bounded_texel(u0, texture->width, render[OV_U_MASK], texture->clamp & OV_CLAMP_U);
    ty = bounded_texel(v0, texture->height, render[OV_V_MASK], texture->clamp & OV_CLAMP_V);
    *pixel = point_texel(texture, render, tx, ty);
    if (render[OV_FILTER]) {
        unsigned fx = (unsigned) ((u - u0) * 256), fy = (unsigned) ((v - v0) * 256);
        unsigned next_x = bounded_texel(u0 + 1, texture->width, render[OV_U_MASK], texture->clamp & OV_CLAMP_U);
        unsigned next_y = bounded_texel(v0 + 1, texture->height, render[OV_V_MASK], texture->clamp & OV_CLAMP_V);
        unsigned top_right = point_texel(texture, render, next_x, ty);
        unsigned bottom_left = point_texel(texture, render, tx, next_y);
        unsigned bottom_right = point_texel(texture, render, next_x, next_y);

        *pixel = lerp_texel(lerp_texel(*pixel, top_right, fx),
                            lerp_texel(bottom_left, bottom_right, fx), fy);
    }
    return 1;
}

void
ov_draw_triangle(unsigned short *pixels, unsigned width, unsigned height,
                 unsigned pitch, const ov_triangle *triangle, const ov_color_state *color,
                 const ov_texture *texture, const ov_depth *depth)
{
    const unsigned *vertex_rgb;
    ov_point points[3];
    ov_point first_sample;
    ov_edge_value area;
    ov_edge edges[3];
    unsigned rgb[3] = { 0 };
    ov_point uv[3] = { { 0, 0 } };
    double qs[3], zs[3] = { 0 };
    double alpha[3] = { 0 }, fog[3] = { 0 };
    unsigned short flat;
    const double *q = 0;
    double inverse_area = 0.0;
    int left, top, right, bottom;
    unsigned min_x, min_y, max_x, max_y;
    unsigned i, y;

    if (pixels == 0 || triangle == 0 || color == 0 || width == 0 || height == 0
        || width > OV_RASTER_PIXEL_LIMIT || height > OV_RASTER_PIXEL_LIMIT
        || pitch < width || pitch > INT_MAX / sizeof(*pixels) / height
        || !ov_triangle_valid(triangle)
        || (texture && (!triangle->has_uv || !texture->pixels || !texture->width || !texture->height
                        || texture->width > OV_RASTER_PIXEL_LIMIT || texture->height > OV_RASTER_PIXEL_LIMIT))
        || (depth && (!depth->pixels || depth->pitch < width
                      || depth->pitch > INT_MAX / sizeof(*pixels) / height)))
        return;

    flat = ov_pack_color(color->foreground, color->format);
    for (i = 0; i < 3; ++i)
        points[i] = triangle->points[i];
    vertex_rgb = triangle->shaded ? triangle->rgb : 0;
    area = edge_at(points[0], points[1], points[2]);
    if (area == 0)
        return;
    if (area < 0) {
        ov_point swap = points[1];
        points[1] = points[2];
        points[2] = swap;
    }
    if (vertex_rgb || texture || depth || triangle->has_alpha || triangle->has_fog) {
        unsigned second = area < 0 ? 2 : 1;
        unsigned third = area < 0 ? 1 : 2;

        if (texture) {
            uv[0] = triangle->uv[0];
            uv[1] = triangle->uv[second];
            uv[2] = triangle->uv[third];
            if (triangle->has_q) {
                qs[0] = triangle->q[0];
                qs[1] = triangle->q[second];
                qs[2] = triangle->q[third];
                q = qs;
            }
        }
        if (depth && triangle->has_z) {
            /* The vertex ABI uses 16.16; the depth iterator uses 21.11. */
            zs[0] = triangle->z[0] >> 5;
            zs[1] = triangle->z[second] >> 5;
            zs[2] = triangle->z[third] >> 5;
        }
        if (vertex_rgb) {
            rgb[0] = vertex_rgb[0];
            rgb[1] = vertex_rgb[second];
            rgb[2] = vertex_rgb[third];
        }
        if (triangle->has_alpha) {
            alpha[0] = triangle->alpha[0];
            alpha[1] = triangle->alpha[second];
            alpha[2] = triangle->alpha[third];
        }
        if (triangle->has_fog) {
            fog[0] = triangle->fog[0];
            fog[1] = triangle->fog[second];
            fog[2] = triangle->fog[third];
        }
        inverse_area = 1.0 / (double) (area < 0 ? -area : area);
    }

    left = right = points[0].x;
    top = bottom = points[0].y;
    for (i = 1; i < 3; ++i) {
        if (points[i].x < left)
            left = points[i].x;
        if (points[i].x > right)
            right = points[i].x;
        if (points[i].y < top)
            top = points[i].y;
        if (points[i].y > bottom)
            bottom = points[i].y;
    }
    min_x = clip_bound(left, width, 0);
    min_y = clip_bound(top, height, 0);
    max_x = clip_bound(right, width, OV_FIXED_ONE - 1);
    max_y = clip_bound(bottom, height, OV_FIXED_ONE - 1);
    scissor_bounds(color->render[OV_SCISSOR_X], &min_x, &max_x);
    scissor_bounds(color->render[OV_SCISSOR_Y], &min_y, &max_y);
    if (min_x >= max_x || min_y >= max_y)
        return;

    first_sample.x = (int) min_x * OV_FIXED_ONE + OV_FIXED_HALF;
    first_sample.y = (int) min_y * OV_FIXED_ONE + OV_FIXED_HALF;
    start_edge(&edges[0], points[0], points[1], first_sample);
    start_edge(&edges[1], points[1], points[2], first_sample);
    start_edge(&edges[2], points[2], points[0], first_sample);

    for (y = min_y; y < max_y; ++y) {
        unsigned short *row = pixels + y * pitch;
        unsigned short *zrow = depth ? depth->pixels + y * depth->pitch : 0;
        ov_edge_value a = edges[0].row;
        ov_edge_value b = edges[1].row;
        ov_edge_value c = edges[2].row;
        unsigned x;

        for (x = min_x; x < max_x; ++x) {
            if (a >= 0 && b >= 0 && c >= 0) {
                if (vertex_rgb || texture || depth || triangle->has_alpha || color->blend
                    || color->render[OV_DITHER_ENABLE] || color->render[OV_FOG_ENABLE]
                    || color->render[OV_ALPHA_REJECT] || color->render[OV_DST_BGR]
                    || color->render[OV_YUV_TO_RGB] || color->render[OV_ALU_MODE] != 12
                    || color->render[OV_PLANE_MASK] != 0xffffu) {
                    /* The edge opposite each vertex gives its barycentric
                       weight. Undo the coverage bias before shading. */
                    double w0 = (double) (b + edges[1].bias) * inverse_area;
                    double w1 = (double) (c + edges[2].bias) * inverse_area;
                    double w2 = (double) (a + edges[0].bias) * inverse_area;
                    unsigned z = 0;
                    if (zrow) {
                        z = depth->constant >> 16;
                        if (triangle->has_z) {
                            double interpolated = zs[0] + w1 * (zs[1] - zs[0]) + w2 * (zs[2] - zs[0]);
                            z = (unsigned) interpolated >> 11;
                        }
                    }
                    if (!zrow || depth_passes(z, zrow[x], depth->mode)) {
                        unsigned value = color->foreground;
                        int drawn = 1;

                        if (vertex_rgb && (!texture || texture->function != OV_TEX_REPLACE)) {
                            unsigned red = interpolate_channel(rgb, 16, w0, w1, w2);
                            unsigned green = interpolate_channel(rgb, 8, w0, w1, w2);
                            unsigned blue = interpolate_channel(rgb, 0, w0, w1, w2);

                            value = (value & 0xff000000u) | (red << 16) | (green << 8) | blue;
                        }
                        if (triangle->has_alpha && (!texture || texture->function != OV_TEX_REPLACE)) {
                            double a8 = alpha[0] + w1 * (alpha[1] - alpha[0]) + w2 * (alpha[2] - alpha[0]);
                            unsigned fixed = a8 <= 0 ? 0 : a8 >= 255 * 65536 ? 255 : (unsigned) a8 / 65536;
                            value = (value & 0x00ffffffu) | (fixed << 24);
                        }
                        if (texture) {
                            unsigned texel;

                            drawn = sample_texture(texture, color->render, uv, q, w0, w1, w2, &texel);
                            if (drawn)
                                value = texture_color(texture->function, value, texel);
                        }
                        if (drawn && (!color->render[OV_ALPHA_REJECT]
                            || (value >> 24) > color->render[OV_ALPHA_THRESHOLD])) {
                            if (color->render[OV_FOG_ENABLE] && !color->render[OV_YUV_TO_RGB]) {
                                unsigned factor = color->render[OV_FOG_FACTOR];
                                if (triangle->has_fog) {
                                    double f = fog[0] + w1 * (fog[1] - fog[0]) + w2 * (fog[2] - fog[0]);
                                    factor = f <= 0 ? 0 : f >= 255 * 65536 ? 255 : (unsigned) f / 65536;
                                }
                                value = fog_color(value, color->render[OV_FOG_COLOR], factor);
                            }
                            row[x] = ov_color_write_pixel(color, value, row[x], x, y);
                            if (zrow && depth->write)
                                zrow[x] = (unsigned short) z;
                        }
                    }
                } else {
                    row[x] = flat;
                }
            }
            a += edges[0].step_x;
            b += edges[1].step_x;
            c += edges[2].step_x;
        }
        edges[0].row += edges[0].step_y;
        edges[1].row += edges[1].step_y;
        edges[2].row += edges[2].step_y;
    }
}


static void
segment_pixel(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
              int x, int y, const ov_triangle *vertex, const ov_color_state *color,
              const ov_texture *texture, const ov_depth *depth, unsigned coverage)
{
    ov_triangle square = *vertex;
    unsigned short old_pixel, *target;

    if (!coverage || x < 0 || y < 0 || (unsigned) x >= width || (unsigned) y >= height)
        return;
    target = pixels + (unsigned) y * pitch + (unsigned) x;
    old_pixel = *target;
    square.points[0].x = x * OV_FIXED_ONE;
    square.points[0].y = y * OV_FIXED_ONE;
    square.points[1] = square.points[0];
    square.points[2] = square.points[0];
    square.points[1].x += OV_FIXED_ONE;
    square.points[2].y += OV_FIXED_ONE;
    /* The coverage diagonal crosses the pixel center, so use the triangle
       which owns that edge under the rasterizer's top-left rule. */
    square.points[0].x += OV_FIXED_ONE;
    square.points[0].y += OV_FIXED_ONE;
    ov_draw_triangle(pixels, width, height, pitch, &square, color, texture, depth);
    if (coverage < 255 && *target != old_pixel) {
        unsigned mixed = lerp_texel(ov_unpack_color(old_pixel, color->format),
                                    ov_unpack_color(*target, color->format), coverage);
        unsigned mask = color->render[OV_PLANE_MASK];
        *target = (unsigned short) ((old_pixel & ~mask) | (ov_pack_color(mixed, color->format) & mask));
    }
}

static void
segment_vertex(ov_triangle *vertex, const ov_triangle *segment, double position)
{
    double other = 1.0 - position;
    double uv_position = position;
    unsigned rgb, i;

    rgb = interpolate_channel(segment->rgb, 16, other, position, 0) << 16;
    rgb |= interpolate_channel(segment->rgb, 8, other, position, 0) << 8;
    rgb |= interpolate_channel(segment->rgb, 0, other, position, 0);
    if (segment->has_q) {
        double denominator = other * segment->q[0] + position * segment->q[1];
        if (denominator > 0)
            uv_position = position * segment->q[1] / denominator;
    }
    for (i = 0; i < 3; ++i) {
        vertex->rgb[i] = rgb;
        vertex->q[i] = 1;
        vertex->uv[i].x = (int) ((1.0 - uv_position) * segment->uv[0].x + uv_position * segment->uv[1].x);
        vertex->uv[i].y = (int) ((1.0 - uv_position) * segment->uv[0].y + uv_position * segment->uv[1].y);
        vertex->z[i] = (unsigned) (other * segment->z[0] + position * segment->z[1]);
        vertex->alpha[i] = (int) (other * segment->alpha[0] + position * segment->alpha[1]);
        vertex->fog[i] = (int) (other * segment->fog[0] + position * segment->fog[1]);
    }
}

void
ov_draw_segment(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                const ov_triangle *segment, const ov_color_state *color,
                const ov_texture *texture, const ov_depth *depth, int last_pixel, int antialias)
{
    double x0, y0, x1, y1, major0, major1, minor0, minor1, major_span;
    int major, end, direction, steep, inside_positive;
    ov_triangle vertex;

    if (!pixels || !segment || !color || !ov_triangle_valid(segment)
        || width > OV_RASTER_PIXEL_LIMIT || height > OV_RASTER_PIXEL_LIMIT
        || pitch < width || !height || pitch > INT_MAX / sizeof(*pixels) / height)
        return;
    x0 = (double) segment->points[0].x / OV_FIXED_ONE;
    y0 = (double) segment->points[0].y / OV_FIXED_ONE;
    x1 = (double) segment->points[1].x / OV_FIXED_ONE;
    y1 = (double) segment->points[1].y / OV_FIXED_ONE;
    steep = y1 - y0 > (x1 > x0 ? x1 - x0 : x0 - x1)
            || y0 - y1 > (x1 > x0 ? x1 - x0 : x0 - x1);
    major0 = steep ? y0 : x0;
    major1 = steep ? y1 : x1;
    minor0 = steep ? x0 : y0;
    minor1 = steep ? x1 : y1;
    major = floor_coordinate(major0);
    end = floor_coordinate(major1);
    direction = end < major ? -1 : 1;
    major_span = major1 - major0;
    inside_positive = steep ? y1 < y0 : x1 >= x0;
    vertex = *segment;
    for (; major != end || last_pixel; major += direction) {
        double position = major_span ? (major - major0) / major_span : 0;
        double minor;
        int cell;

        if (major == end)
            position = major_span ? 1 : 0;
        else if (position < 0)
            position = 0;
        else if (position > 1)
            position = 1;
        minor = minor0 + position * (minor1 - minor0);
        cell = floor_coordinate(minor + (antialias ? 0.0 : 0.5));
        segment_vertex(&vertex, segment, position);
        if (antialias) {
            unsigned next = (unsigned) ((minor - cell) * 255);
            if (antialias == 1 || !inside_positive || !next)
                segment_pixel(pixels, width, height, pitch, steep ? cell : major, steep ? major : cell,
                              &vertex, color, texture, depth, 255 - next);
            ++cell;
            if (antialias == 1 || inside_positive)
                segment_pixel(pixels, width, height, pitch, steep ? cell : major, steep ? major : cell,
                              &vertex, color, texture, depth, next);
        } else {
            segment_pixel(pixels, width, height, pitch, steep ? cell : major, steep ? major : cell,
                          &vertex, color, texture, depth, 255);
        }
        if (major == end)
            break;
    }
}


static unsigned
pixel_command_word(const unsigned char *p)
{
    return (unsigned) p[0] | ((unsigned) p[1] << 8) | ((unsigned) p[2] << 16) | ((unsigned) p[3] << 24);
}

void
ov_draw_warp(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
             const ov_warp *warp, const ov_color_state *color,
             const ov_texture *texture, const ov_depth *depth)
{
    unsigned x, y, columns, rows;
    ov_triangle point = { 0 };

    if (!warp || !warp->coordinates || !texture || warp->x >= width || warp->y >= height
        || warp->width > OV_RASTER_PIXEL_LIMIT || warp->height > OV_RASTER_PIXEL_LIMIT)
        return;
    columns = width - warp->x;
    if (columns > warp->width)
        columns = warp->width;
    rows = height - warp->y;
    if (rows > warp->height)
        rows = warp->height;
    point.has_uv = 1;
    for (y = 0; y < rows; ++y) {
        const unsigned char *row = (const unsigned char *) warp->coordinates + y * warp->width * 8;
        for (x = 0; x < columns; ++x) {
            unsigned i;
            int u = ov_signed_word(warp->u_offset + pixel_command_word(row + x * 8));
            int v = ov_signed_word(warp->v_offset + pixel_command_word(row + x * 8 + 4));

            for (i = 0; i < 3; ++i) {
                point.points[i].x = (int) (warp->x + x) * 65536;
                point.points[i].y = (int) (warp->y + y) * 65536;
                point.uv[i].x = u;
                point.uv[i].y = v;
            }
            ov_draw_segment(pixels, width, height, pitch, &point, color, texture, depth, 1, 0);
        }
    }
}


static ov_triangle
packet_vertex(unsigned argb, unsigned z, int u, int v, int colored)
{
    ov_triangle point = { 0 };
    unsigned i;

    point.shaded = colored;
    point.has_alpha = colored;
    point.has_z = 1;
    point.has_uv = 1;
    for (i = 0; i < 3; ++i) {
        point.rgb[i] = argb & 0x00ffffffu;
        point.alpha[i] = (int) (argb >> 24) * OV_FIXED_ONE;
        point.z[i] = z;
        point.uv[i].x = u;
        point.uv[i].y = v;
    }
    return point;
}

void
ov_draw_composite(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                  const ov_composite *blit, const ov_color_state *color,
                  const ov_texture *texture, const ov_depth *depth)
{
    const ov_warp *rect = &blit->rectangle;
    unsigned x, y, columns, rows, z = depth ? depth->constant : 0;
    int u0, v0;
    double du, dv;

    if (!rect->coordinates || rect->x >= width || rect->y >= height || !rect->width || !rect->height)
        return;
    columns = width - rect->x;
    if (columns > rect->width)
        columns = rect->width;
    rows = height - rect->y;
    if (rows > rect->height)
        rows = rect->height;
    u0 = ov_signed_word(rect->u_offset);
    v0 = ov_signed_word(rect->v_offset);
    du = ((double) ov_signed_word(blit->u_end) - u0) / rect->width;
    dv = ((double) ov_signed_word(blit->v_end) - v0) / rect->height;
    for (y = 0; y < rows; ++y) {
        const unsigned char *row = (const unsigned char *) rect->coordinates + y * rect->width * 4;
        for (x = 0; x < columns; ++x) {
            ov_triangle point = packet_vertex(pixel_command_word(row + 4 * x), z,
                                              (int) (u0 + x * du), (int) (v0 + y * dv), 1);
            segment_pixel(pixels, width, height, pitch, (int) (rect->x + x), (int) (rect->y + y),
                          &point, color, texture, depth, 255);
        }
    }
}

static int
signed_half(unsigned half)
{
    half &= 0xffffu;
    return half < 0x8000u ? (int) half : (int) half - 65536;
}

void
ov_draw_particles(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
                  const void *data, unsigned count, const ov_color_state *color,
                  const ov_texture *texture, const ov_depth *depth)
{
    const unsigned char *record = data;
    unsigned i;

    for (i = 0; i < count; ++i, record += 16) {
        unsigned xy = pixel_command_word(record);
        unsigned size = pixel_command_word(record + 4);
        int x = signed_half(xy >> 16), y = signed_half(xy);
        int right = x + (int) (size >> 16), bottom = y + (int) (size & 0xffffu);
        ov_triangle first, second;

        if (x >= right || y >= bottom || right <= 0 || bottom <= 0
            || x >= (int) width || y >= (int) height
            || x < -OV_RASTER_PIXEL_LIMIT || y < -OV_RASTER_PIXEL_LIMIT
            || right > OV_RASTER_PIXEL_LIMIT || bottom > OV_RASTER_PIXEL_LIMIT)
            continue;
        first = packet_vertex(pixel_command_word(record + 12), pixel_command_word(record + 8), 0, 0, 1);
        first.points[0].x = x * OV_FIXED_ONE;
        first.points[0].y = y * OV_FIXED_ONE;
        first.points[1].x = right * OV_FIXED_ONE;
        first.points[1].y = y * OV_FIXED_ONE;
        first.points[2].x = right * OV_FIXED_ONE;
        first.points[2].y = bottom * OV_FIXED_ONE;
        first.uv[1].x = OV_FIXED_ONE;
        first.uv[2].x = first.uv[2].y = OV_FIXED_ONE;
        second = first;
        second.points[1] = first.points[2];
        second.uv[1] = first.uv[2];
        second.points[2].x = x * OV_FIXED_ONE;
        second.uv[2].x = 0;
        ov_draw_triangle(pixels, width, height, pitch, &first, color, texture, depth);
        ov_draw_triangle(pixels, width, height, pitch, &second, color, texture, depth);
    }
}

static int
project_q(double coordinate, double q)
{
    double fixed = coordinate * 8388608.0 / q;
    return fixed < INT_MIN ? INT_MIN : fixed > INT_MAX ? INT_MAX : (int) fixed;
}

void
ov_draw_qspans(unsigned short *pixels, unsigned width, unsigned height, unsigned pitch,
               const void *data, unsigned count, const ov_color_state *color,
               const ov_texture *texture, const ov_depth *depth)
{
    const unsigned char *payload = data;
    int duq = ov_signed_word(pixel_command_word(payload));
    int dvq = ov_signed_word(pixel_command_word(payload + 4));
    int dq = ov_signed_word(pixel_command_word(payload + 8));
    int dz = ov_signed_word(pixel_command_word(payload + 12));
    unsigned i;

    payload += 16;
    for (i = 0; i < count; ++i, payload += 24) {
        unsigned xy = pixel_command_word(payload);
        unsigned length = pixel_command_word(payload + 4);
        int x0 = signed_half(xy >> 16), y = signed_half(xy);
        int first = x0 < 0 ? 0 : x0;
        int last, x;
        int uq = ov_signed_word(pixel_command_word(payload + 8));
        int vq = ov_signed_word(pixel_command_word(payload + 12));
        unsigned q = pixel_command_word(payload + 16), z = pixel_command_word(payload + 20);

        if (!length || length > 65535u || y < 0 || y >= (int) height)
            continue;
        last = x0 + (int) length;
        if (last > (int) width)
            last = (int) width;
        for (x = first; x < last; ++x) {
            double step = x - x0;
            double denominator = q + step * dq;
            double raw_depth = z + step * dz;
            unsigned depth_word;
            int u = 0, v = 0;
            ov_triangle point;

            if (raw_depth < 0 || raw_depth >= 4294967296.0) {
                if (color->render[OV_Z_SCISSOR])
                    continue;
                raw_depth -= floor_coordinate(raw_depth / 4294967296.0) * 4294967296.0;
            }
            depth_word = (unsigned) raw_depth;
            if (texture) {
                if (denominator <= 0)
                    continue;
                u = project_q(uq + step * duq, denominator);
                v = project_q(vq + step * dvq, denominator);
            }
            point = packet_vertex(0, depth_word, u, v, 0);
            segment_pixel(pixels, width, height, pitch, x, y, &point, color, texture, depth, 255);
        }
    }
}
