/* SPDX-License-Identifier: MIT */
#include <limits.h>
#include "board.h"
#include "../../../risc-toolchain/firmware/protocol.h"

enum { Q_OR_X, TEX_U, DEPTH, TEX_V, RED, ALPHA, GREEN, BLUE, ATTRIBUTES };

struct vertex {
    double x, y;
    double value[ATTRIBUTES];
};

int
rr_board_pitch(unsigned pitch)
{
    static const unsigned base[] = { 0, 256, 512, 1024, 4, 768, 576, 1152 };
    static const unsigned extra[] = { 0, 16, 32, 64, 128, 1024, 2048, 4096 };
    unsigned hi, lo;

    for (hi = 0; hi < 8; ++hi)
        for (lo = 0; lo < 8; ++lo)
            if (pitch && base[lo] + extra[hi] == pitch)
                return (int) (lo | (hi << 4));
    return -1;
}

static v_u32
register_word(double value)
{
    if (value >= LONG_MAX)
        return (v_u32) LONG_MAX;
    if (value <= LONG_MIN)
        return (v_u32) LONG_MIN;
    return (v_u32) (long) value;
}

static int
pixel_bound(double boundary)
{
    double center = boundary - 0.5;
    int rounded = (int) center;
    return rounded + (center > rounded);
}

static double
texture_multiplier(unsigned multiplier, unsigned size)
{
    return multiplier == UINT_MAX ? size : multiplier / 65536.0;
}

static int
texture_axis_valid(unsigned size, unsigned mask, int clamp)
{
    return size && size <= OV_RASTER_PIXEL_LIMIT
        && (clamp || mask != UINT_MAX || !(size & (size - 1)));
}

static int
board_state(struct rr_board *board, const struct rr_board_surface *target,
            const struct rr_board_surface *texture, unsigned function, unsigned clamp,
            const struct rr_board_surface *depth, const ov_color_state *color,
            unsigned depth_mode, unsigned depth_write)
{
    int dst_stride = rr_board_pitch(target->pitch);
    int tex_stride = texture ? rr_board_pitch(texture->pitch) : 0;
    int z_stride = depth ? rr_board_pitch(depth->pitch) : 0;
    unsigned src_mode = 0, src_mask = 0;
    unsigned plane_mask = color->render[OV_PLANE_MASK] & 65535u;
    unsigned dst_mode = (color->render[OV_ALU_MODE] & 15u) | (depth_mode << 12)
        | (depth_write ? 0x10000u : 0) | (color->render[OV_ALPHA_REJECT] ? 0x2000000u : 0)
        | (color->render[OV_DITHER_ENABLE] ? 0x100000u : 0);
    v_u32 state[] = {
        VUC_RASTER_STATE, 17, 0, 0, 1, 0, 2, 0, 3, 0,
        4, target->address, 5, 0, 6, target->format, 7, plane_mask | (plane_mask << 16),
        12, 0, 14, target->width, 15, target->height, 16, 0,
        19, color->foreground, 23, color->render[OV_CHROMA_COLOR], 26, color->render[OV_CHROMA_MASK],
        29, color->render[OV_ALPHA_THRESHOLD], 17, color->render[OV_DITHER_OFFSET]
    };

    if (target->format != V_PIXFMT_565 || dst_stride < 0 || tex_stride < 0 || z_stride < 0
        || color->render[OV_FOG_ENABLE]
        || color->render[OV_PATTERN_ENABLE] || color->render[OV_SWAP_UV]
        || color->render[OV_SRC_BGR] || color->render[OV_DST_BGR])
        return 0;
    if (color->blend)
        dst_mode |= 0x80000u | (color->src_factor << 4) | (color->dst_factor << 8);
    if (texture) {
        unsigned mask_u = color->render[OV_U_MASK], mask_v = color->render[OV_V_MASK];

        if ((texture->format != V_PIXFMT_8A && (texture->format < V_PIXFMT_565 || texture->format > V_PIXFMT_1555))
            || !texture_axis_valid(texture->width, mask_u, clamp & OV_CLAMP_U)
            || !texture_axis_valid(texture->height, mask_v, clamp & OV_CLAMP_V))
            return 0;
        src_mode = texture->format | (function << 4) | (color->render[OV_FILTER] ? 0x80u : 0)
            | (color->render[OV_SRC_NO_PAD] ? 0x200u : 0)
            | ((clamp & OV_CLAMP_U) ? 0x8000u : 0) | ((clamp & OV_CLAMP_V) ? 0x10000u : 0);
        if (color->render[OV_CHROMA_ENABLE])
            return 0;
        if (mask_u >= texture->width)
            mask_u = texture->width - 1;
        if (mask_v >= texture->height)
            mask_v = texture->height - 1;
        src_mask = mask_u | (mask_v << 16);
        state[3] = texture->address;
    }
    state[5] = src_mode;
    state[7] = src_mask;
    state[9] = (unsigned) tex_stride | ((unsigned) dst_stride << 8) | ((unsigned) z_stride << 16);
    state[13] = dst_mode;
    state[25] = depth ? depth->address : 0;
    return rr_board_emit(board, state, sizeof(state) / sizeof(state[0]));
}

int
rr_board_triangle(struct rr_board *board, const struct rr_board_surface *target,
                  const struct rr_board_surface *texture, unsigned texture_func, unsigned clamp,
                  const struct rr_board_surface *depth, const ov_color_state *color,
                  unsigned depth_mode, unsigned depth_write, unsigned depth_value,
                  const ov_triangle *triangle)
{
    struct vertex vertices[3];
    double horizontal[ATTRIBUTES], vertical[ATTRIBUTES];
    double dx1, dy1, dx2, dy2, determinant;
    int clip_first, clip_last, first_y, last_y, row;
    unsigned i, field;
    int perspective = texture && triangle->has_q;

    for (i = 0; i < 3; ++i) {
        struct vertex *vertex = &vertices[i];
        unsigned rgb = triangle->shaded ? triangle->rgb[i] : color->foreground;
        unsigned z = triangle->has_z ? triangle->z[i] : depth_value;
        double q = perspective ? triangle->q[i] / 16777216.0 : 1.0;
        double u = triangle->has_uv ? triangle->uv[i].x : ov_signed_word(color->render[OV_DRAW_U]);
        double v = triangle->has_uv ? triangle->uv[i].y : ov_signed_word(color->render[OV_DRAW_V]);

        if (perspective && q <= 0.0)
            return 0;
        vertex->x = triangle->points[i].x / 65536.0;
        vertex->y = triangle->points[i].y / 65536.0;
        vertex->value[Q_OR_X] = q * 16777216.0;
        vertex->value[TEX_U] = texture ? q * (u * texture_multiplier(color->render[OV_U_MULTIPLIER], texture->width)
            + ov_signed_word(color->render[OV_U_OFFSET])) : 0;
        vertex->value[TEX_V] = texture ? q * (v * texture_multiplier(color->render[OV_V_MULTIPLIER], texture->height)
            + ov_signed_word(color->render[OV_V_OFFSET])) : 0;
        vertex->value[DEPTH] = z / 32.0;
        vertex->value[RED] = ((rgb >> 16) & 255u) * 65536.0;
        vertex->value[GREEN] = ((rgb >> 8) & 255u) * 65536.0;
        vertex->value[BLUE] = (rgb & 255u) * 65536.0;
        vertex->value[ALPHA] = triangle->has_alpha ? triangle->alpha[i] : (color->foreground >> 24) * 65536.0;
    }
    dx1 = vertices[1].x - vertices[0].x;
    dx2 = vertices[2].x - vertices[0].x;
    dy1 = vertices[1].y - vertices[0].y;
    dy2 = vertices[2].y - vertices[0].y;
    determinant = dx1 * dy2 - dx2 * dy1;
    if (determinant == 0)
        return 1;
    if (!board_state(board, target, texture, texture_func, clamp, depth, color, depth_mode, depth_write))
        return 0;
    for (field = 0; field < ATTRIBUTES; ++field) {
        double first = vertices[1].value[field] - vertices[0].value[field];
        double second = vertices[2].value[field] - vertices[0].value[field];
        horizontal[field] = (first * dy2 - second * dy1) / determinant;
        vertical[field] = (second * dx1 - first * dx2) / determinant;
    }

    first_y = (int) (color->render[OV_SCISSOR_Y] >> 16);
    last_y = color->render[OV_SCISSOR_Y] & 65535u;
    if (last_y > (int) target->height)
        last_y = target->height;
    {
        int top = pixel_bound(vertices[0].y), bottom = top;
        for (i = 1; i < 3; ++i) {
            int y = pixel_bound(vertices[i].y);
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
        if (first_y < top) first_y = top;
        if (last_y > bottom) last_y = bottom;
    }
    clip_first = color->render[OV_SCISSOR_X] >> 16;
    clip_last = color->render[OV_SCISSOR_X] & 65535u;
    if (clip_last > (int) target->width)
        clip_last = target->width;
    for (row = first_y; row < last_y; ++row) {
        double sample_y = row + 0.5, intersections[2];
        unsigned count = 0;
        int first, last;
        v_u32 span[5 + 2 * ATTRIBUTES];

        for (i = 0; i < 3; ++i) {
            const struct vertex *a = &vertices[i], *b = &vertices[(i + 1) % 3];
            if ((a->y <= sample_y && sample_y < b->y) || (b->y <= sample_y && sample_y < a->y))
                intersections[count++] = a->x + (sample_y - a->y) * (b->x - a->x) / (b->y - a->y);
        }
        if (count != 2)
            continue;
        first = pixel_bound(intersections[0]);
        last = pixel_bound(intersections[1]);
        if (first > last) {
            int swap = first;
            first = last;
            last = swap;
        }
        if (first < clip_first)
            first = clip_first;
        if (last > clip_last)
            last = clip_last;
        if (last <= first)
            continue;

        span[0] = VUC_RASTER_SPAN;
        span[1] = (v_u32) first << 16;
        span[2] = (v_u32) row << 16;
        span[3] = (v_u32) (last - first);
        span[4] = (perspective ? 5u : 4u) | (13u << 4) | (7u << 9);
        for (field = 0; field < ATTRIBUTES; ++field) {
            double value = vertices[0].value[field] + horizontal[field] * (first + 0.5 - vertices[0].x)
                + vertical[field] * (sample_y - vertices[0].y);
            span[5 + field] = register_word(value);
            span[5 + ATTRIBUTES + field] = register_word(horizontal[field]);
        }
        if (!perspective) {
            span[5] = span[1];
            span[5 + ATTRIBUTES] = 65536;
        }
        if (!rr_board_emit(board, span, sizeof(span) / sizeof(span[0])))
            return 0;
    }
    return 1;
}

static int
signed_half(unsigned value)
{
    value &= 65535u;
    return value < 32768u ? (int) value : (int) value - 65536;
}

int
rr_board_qspans(struct rr_board *board, const struct rr_board_surface *target,
                const struct rr_board_surface *texture, unsigned texture_func, unsigned clamp,
                const struct rr_board_surface *depth, const ov_color_state *color,
                unsigned depth_mode, unsigned depth_write, const v_u32 *data, unsigned count)
{
    int du = ov_signed_word(data[0]), dv = ov_signed_word(data[1]);
    int dq = ov_signed_word(data[2]), dz = ov_signed_word(data[3]);
    int left = color->render[OV_SCISSOR_X] >> 16, right = color->render[OV_SCISSOR_X] & 65535u;
    int top = color->render[OV_SCISSOR_Y] >> 16, bottom = color->render[OV_SCISSOR_Y] & 65535u;
    double multiplier_u = texture ? texture_multiplier(color->render[OV_U_MULTIPLIER], texture->width) : 0;
    double multiplier_v = texture ? texture_multiplier(color->render[OV_V_MULTIPLIER], texture->height) : 0;
    double bias_u = texture ? ov_signed_word(color->render[OV_U_OFFSET]) / 16777216.0 : 0;
    double bias_v = texture ? ov_signed_word(color->render[OV_V_OFFSET]) / 16777216.0 : 0;
    unsigned row;

    if (!board_state(board, target, texture, texture_func, clamp, depth, color, depth_mode, depth_write))
        return 0;
    if (right > (int) target->width)
        right = (int) target->width;
    if (bottom > (int) target->height)
        bottom = (int) target->height;
    data += 4;
    for (row = 0; row < count; ++row, data += 6) {
        int x = signed_half(data[0] >> 16), y = signed_half(data[0]);
        int first = x < left ? left : x, last;

        if (!data[1] || data[1] > 65535u || y < top || y >= bottom)
            continue;
        last = x + (int) data[1];
        if (last > right)
            last = right;
        while (first < last) {
            double offset = first - x;
            double q = data[4] + offset * dq;
            double z = data[5] + offset * dz;
            double q_end, scale, u_scale, v_scale;
            unsigned wrapped_z;
            int end = last;
            v_u32 span[5 + 2 * ATTRIBUTES] = { VUC_RASTER_SPAN };

            if ((texture && q <= 0.0) || (color->render[OV_Z_SCISSOR] && (z < 0 || z >= 4294967296.0))) {
                ++first;
                continue;
            }
            /* End the packet before a denominator crosses zero or depth wraps. */
            if (texture && dq < 0 && q + (end - first - 1) * (double) dq <= 0.0)
                end = first + (int) ((q - 1.0) / -(double) dq) + 1;
            wrapped_z = (unsigned) (long long) z;
            if (dz < 0 && wrapped_z + (end - first - 1) * (double) dz < 0.0)
                end = first + (int) (wrapped_z / -(double) dz) + 1;
            else if (dz > 0 && wrapped_z + (end - first - 1) * (double) dz >= 4294967296.0)
                end = first + (int) ((4294967295.0 - wrapped_z) / dz) + 1;
            q_end = q + (end - first - 1) * (double) dq;
            scale = texture ? 16777216.0 / (q > q_end ? q : q_end) : 0;
            u_scale = scale * multiplier_u / 2.0;
            v_scale = scale * multiplier_v / 2.0;
            span[1] = (v_u32) first << 16;
            span[2] = (v_u32) y << 16;
            span[3] = (v_u32) (end - first);
            span[4] = (texture ? 5u : 4u) | (13u << 4) | (7u << 9);
            span[5 + Q_OR_X] = texture ? register_word(q * scale) : span[1];
            span[5 + TEX_U] = register_word((ov_signed_word(data[2]) + offset * du) * u_scale + q * scale * bias_u);
            span[5 + TEX_V] = register_word((ov_signed_word(data[3]) + offset * dv) * v_scale + q * scale * bias_v);
            span[5 + DEPTH] = register_word(wrapped_z / 32.0);
            span[5 + RED] = ((color->foreground >> 16) & 255u) << 16;
            span[5 + GREEN] = ((color->foreground >> 8) & 255u) << 16;
            span[5 + BLUE] = (color->foreground & 255u) << 16;
            span[5 + ALPHA] = (color->foreground >> 24) << 16;
            span[5 + ATTRIBUTES + Q_OR_X] = texture ? register_word(dq * scale) : 65536;
            span[5 + ATTRIBUTES + TEX_U] = register_word(du * u_scale + dq * scale * bias_u);
            span[5 + ATTRIBUTES + TEX_V] = register_word(dv * v_scale + dq * scale * bias_v);
            span[5 + ATTRIBUTES + DEPTH] = register_word(dz / 32.0);
            if (!rr_board_emit(board, span, sizeof(span) / sizeof(span[0])))
                return 0;
            first = end;
        }
    }
    return 1;
}
