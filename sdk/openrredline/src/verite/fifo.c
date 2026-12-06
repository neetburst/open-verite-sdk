/* SPDX-License-Identifier: MIT */
#include <limits.h>

#include "fifo.h"

static v_u32
swap_lanes(v_u32 word, unsigned mode)
{
    if (mode == 1 || mode == 2)
        word = ((word & 0x00ff00ffUL) << 8) | ((word & 0xff00ff00UL) >> 8);
    if (mode == 1 || mode == 3)
        word = (word << 16) | (word >> 16);
    return word;
}

int
rr_fifo_word(struct rr_fifo_reader *reader, unsigned port, v_u32 *word)
{
    const struct rr_command *segment;

    if (reader->segment == reader->end)
        return 0;
    segment = &reader->commands[reader->segment];
    *word = segment->value.fifo.words[reader->offset++];
    /* A packet interprets the FIFO word using its own element width.
       Convert from the descriptor's transport lanes to those host units. */
    *word = swap_lanes(*word, segment->value.fifo.port ^ port);
    if (reader->offset == segment->value.fifo.count) {
        ++reader->segment;
        reader->offset = 0;
    }
    return 1;
}

static int
read_words(struct rr_fifo_reader *reader, unsigned port, v_u32 *values, unsigned count)
{
    unsigned i;

    for (i = 0; i < count; ++i)
        if (!rr_fifo_word(reader, port, &values[i]))
            return 0;
    return 1;
}

struct state_field {
    unsigned header;
    enum rr_command_kind kind;
    unsigned property, max;
};

#define STATE(op, reg, shift) (((op) << 12) | ((shift) << 7) | (reg))
#define FIELD(op, reg, shift, kind, property, max) { STATE(op, reg, shift), kind, property, max }
#define RENDER(op, reg, shift, property, max) FIELD(op, reg, shift, RR_SET_RENDER_SETTING, property, max)

static const struct state_field fields[] = {
    FIELD(1, 0, 0, RR_SET_TEXTURE_BASE, 0, UINT_MAX),
    FIELD(1, 4, 0, RR_SET_DESTINATION_BASE, 0, UINT_MAX),
    FIELD(1, 6, 0, RR_SET_BUFFER_FORMAT, RR_DESTINATION_PLANE, V_PIXFMT_1555),
    RENDER(1, 7, 0, OV_PLANE_MASK, UINT_MAX),
    RENDER(1, 8, 0, OV_PATTERN, UINT_MAX),
    RENDER(1, 13, 0, OV_PATTERN_OFFSET, 31),
    RENDER(1, 14, 0, OV_SCISSOR_X, UINT_MAX),
    RENDER(1, 15, 0, OV_SCISSOR_Y, UINT_MAX),
    FIELD(1, 16, 0, RR_SET_DEPTH_BASE, 0, UINT_MAX),
    RENDER(1, 17, 0, OV_DITHER_OFFSET, UINT_MAX),
    FIELD(3, 19, 0, RR_SET_COLOR, 0, UINT_MAX),
    RENDER(1, 20, 0, OV_BACKGROUND_COLOR, UINT_MAX),
    RENDER(1, 21, 0, OV_FOG_COLOR, UINT_MAX),
    RENDER(1, 22, 0, OV_DST_COLOR, UINT_MAX),
    RENDER(1, 23, 0, OV_CHROMA_COLOR, UINT_MAX),
    RENDER(1, 26, 0, OV_CHROMA_MASK, UINT_MAX),
    RENDER(1, 29, 0, OV_ALPHA_THRESHOLD, 255),
    RENDER(5, 40, 0, OV_U_MULTIPLIER, UINT_MAX),
    RENDER(5, 41, 0, OV_V_MULTIPLIER, UINT_MAX),
    RENDER(6, 42, 0, OV_U_OFFSET, UINT_MAX),
    RENDER(6, 43, 0, OV_V_OFFSET, UINT_MAX),
    FIELD(1, 48, 0, RR_SET_BUFFER_FORMAT, RR_SOURCE_PLANE, V_PIXFMT_4I_1555),
    FIELD(1, 49, 4, RR_SET_SOURCE_FUNCTION, 0, V_SRCFUNC_MODULATE),
    RENDER(1, 50, 7, OV_FILTER, V_SRCFILTER_BILINEAR),
    RENDER(1, 51, 9, OV_SRC_NO_PAD, 1),
    RENDER(1, 52, 10, OV_SWAP_UV, 1),
    RENDER(1, 53, 11, OV_CHROMA_ENABLE, 1),
    RENDER(1, 54, 12, OV_Z_SCISSOR, 1),
    RENDER(1, 55, 13, OV_SRC_BGR, 1),
    RENDER(1, 56, 0, OV_U_MASK, 65535),
    RENDER(1, 57, 16, OV_V_MASK, 65535),
    FIELD(1, 58, 0, RR_SET_BUFFER_STRIDE, RR_SOURCE_PLANE, UINT_MAX),
    FIELD(1, 59, 8, RR_SET_BUFFER_STRIDE, RR_DESTINATION_PLANE, UINT_MAX),
    FIELD(1, 60, 16, RR_SET_BUFFER_STRIDE, RR_DEPTH_PLANE, UINT_MAX),
    FIELD(1, 62, 15, RR_SET_CLAMP, OV_CLAMP_U, 1),
    FIELD(1, 63, 16, RR_SET_CLAMP, OV_CLAMP_V, 1),
    RENDER(1, 64, 0, OV_ALU_MODE, V_ALUMODE_ONE),
    FIELD(1, 65, 4, RR_SET_BLEND_SRC, 0, V_BLENDSRCALPHASATINV),
    FIELD(1, 66, 8, RR_SET_BLEND_DST, 0, V_BLEND1),
    FIELD(1, 67, 12, RR_SET_DEPTH_MODE, 0, V_ZBUFMODE_GE),
    FIELD(1, 68, 16, RR_SET_DEPTH_WRITE, 0, 1),
    RENDER(9, 69, 18, OV_YUV_TO_RGB, 1),
    FIELD(8, 70, 19, RR_SET_BLEND_ENABLE, 0, 1),
    RENDER(10, 71, 20, OV_DITHER_ENABLE, 1),
    RENDER(1, 72, 21, OV_FOG_ENABLE, 1),
    RENDER(1, 74, 23, OV_DST_READ_DISABLE, 1),
    RENDER(1, 75, 24, OV_DST_BGR, 1),
    RENDER(1, 76, 25, OV_ALPHA_REJECT, 1),
    RENDER(1, 80, 0, OV_PATTERN_LENGTH, 31),
    RENDER(1, 81, 16, OV_PATTERN_ENABLE, 1),
    RENDER(1, 82, 17, OV_PATTERN_OPAQUE, 1),
    FIELD(2, 84, 0, RR_SET_DEPTH_VALUE, 0, UINT_MAX),
    FIELD(2, 85, 0, RR_SET_ALPHA, 0, UINT_MAX),
    FIELD(2, 86, 0, RR_SET_COMPONENT, 16, UINT_MAX),
    RENDER(2, 87, 0, OV_DRAW_V, UINT_MAX),
    FIELD(2, 88, 0, RR_SET_COMPONENT, 8, UINT_MAX),
    FIELD(2, 89, 0, RR_SET_COMPONENT, 0, UINT_MAX),
    RENDER(2, 90, 0, OV_DRAW_U, UINT_MAX),
    RENDER(2, 91, 0, OV_FOG_FACTOR, UINT_MAX)
};

#undef FIELD
#undef RENDER

static const struct state_field *
find_state(unsigned header)
{
    unsigned i;

    for (i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
        if (header == fields[i].header)
            return &fields[i];
    return NULL;
}

int
rr_fifo_known_command(v_u32 header)
{
    unsigned opcode = (unsigned) (header & 0xfffUL);

    if (header & 0xf000UL)
        return header == STATE(4, 0, 0) || header == STATE(7, 32, 0) || find_state((unsigned) header);
    return opcode == RR_FIFO_CONTEXT_INIT || (opcode >= RR_FIFO_DISPLAY && opcode <= RR_FIFO_WAIT_DISPLAY)
        || (opcode >= RR_FIFO_SYNC && opcode <= RR_FIFO_MEM_WRITE_RECT)
        || (opcode >= RR_FIFO_MEM_CLEAR_RECT && opcode <= RR_FIFO_BITFILL)
        || opcode == RR_FIFO_PALETTE || (opcode >= RR_FIFO_FRAME_MARKER && opcode <= RR_FIFO_QSPAN)
        || opcode == RR_FIFO_BITBLT_MEM || opcode == RR_FIFO_LOOKUP;
}

static int
bind_plane(v_handle handle, struct rr_command *command, v_u32 address)
{
    unsigned offset;

    if (command->kind == RR_SET_TEXTURE_BASE) {
        command->group = openrredline_resolve_texture(handle, address, &command->value.plane.index);
        return command->group != NULL;
    }
    command->group = openrredline_resolve_address(handle, address, &command->value.plane.index, &offset);
    return command->group && !offset;
}

static v_error
texture_state(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, unsigned header)
{
    struct rr_command command = { RR_SET_TEXTURE_BASE, NULL, { 0 } };
    v_u32 words[8];
    unsigned i;

    if (header == STATE(4, 0, 0)) {
        if (!read_words(reader, V_WORD_FIFO_PORT, words, 5) || !bind_plane(dispatch->handle, &command, words[0]))
            return V_CANNOT_ISSUE_COMMANDS;
        command.value.plane.stride = V_Linebytes(dispatch->handle, words[1]);
        if (!command.value.plane.stride)
            return V_CANNOT_ISSUE_COMMANDS;
        command.value.plane.masks = ((words[2] & 0xffffUL) << 16) | (words[2] >> 16);
        command.value.plane.umult = words[3];
        command.value.plane.vmult = words[4];
    } else {
        if (!read_words(reader, V_WORD_FIFO_PORT, words, 8))
            return V_CANNOT_ISSUE_COMMANDS;
        command.kind = RR_SET_TEXTURE_PALETTE;
        command.value.texture_palette.start = 0;
        command.value.texture_palette.count = 16;
        command.value.texture_palette.format = 0;
        for (i = 0; i < 8; ++i) {
            command.value.texture_palette.entries[2 * i] = words[i] >> 16;
            command.value.texture_palette.entries[2 * i + 1] = words[i] & 0xffffUL;
        }
    }
    return dispatch->submit(dispatch->context, &command);
}

static v_error
register_state(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, unsigned header)
{
    struct rr_command command = { RR_INITIALIZE_STATE, NULL, { 0 } };
    const struct state_field *field;
    v_u32 value;

    if (header == STATE(4, 0, 0) || header == STATE(7, 32, 0))
        return texture_state(reader, dispatch, header);
    field = find_state(header);
    if (!field || !rr_fifo_word(reader, V_WORD_FIFO_PORT, &value))
        return V_CANNOT_ISSUE_COMMANDS;
    if (value > field->max)
        return V_CANNOT_ISSUE_COMMANDS;
    command.kind = field->kind;
    switch (field->kind) {
        case RR_SET_RENDER_SETTING:
            command.value.render.kind = field->property;
            if (field->property == OV_FOG_FACTOR)
                value = ov_alpha_fixed(ov_signed_word((unsigned) value));
            else if (field->property == OV_PATTERN_LENGTH)
                ++value;
            else if (field->property == OV_DITHER_OFFSET)
                value &= 0x33u;
            else if (field->property == OV_CHROMA_COLOR || field->property == OV_CHROMA_MASK)
                value >>= 16;
            command.value.render.value = (unsigned) value;
            break;
        case RR_SET_BUFFER_FORMAT:
            if (value && !ov_color_format_valid((unsigned) value)
                && (value < V_PIXFMT_4I_565 || value > V_PIXFMT_4I_1555))
                return V_CANNOT_ISSUE_COMMANDS;
            command.value.plane.role = field->property;
            command.value.plane.format = (unsigned) value;
            break;
        case RR_SET_BUFFER_STRIDE:
            command.value.plane.role = field->property;
            command.value.plane.stride = V_Linebytes(dispatch->handle, value);
            if (!command.value.plane.stride)
                return V_CANNOT_ISSUE_COMMANDS;
            break;
        case RR_SET_TEXTURE_BASE:
        case RR_SET_DESTINATION_BASE:
        case RR_SET_DEPTH_BASE:
            command.value.plane.stride = 0;
            if (!bind_plane(dispatch->handle, &command, value))
                return V_CANNOT_ISSUE_COMMANDS;
            break;
        case RR_SET_CLAMP:
            command.value.component.mask = field->property;
            command.value.component.value = value ? field->property : 0;
            break;
        case RR_SET_COMPONENT:
            command.value.component.mask = 255u << field->property;
            command.value.component.value = ov_alpha_fixed(ov_signed_word((unsigned) value)) << field->property;
            break;
        case RR_SET_ALPHA:
            command.value.setting = ov_alpha_fixed(ov_signed_word((unsigned) value));
            break;
        default:
            command.value.setting = (unsigned) value;
            break;
    }
    return dispatch->submit(dispatch->context, &command);
}

static v_error
emit_triangle(const struct rr_fifo_dispatch *dispatch, unsigned type, const v_u32 *a,
              const v_u32 *b, const v_u32 *c)
{
    struct rr_command command = { RR_DRAW_TRIANGLE, NULL, { 0 } };

    if (!ov_triangle_from_vertices(&command.value.triangle, type, a, b, c))
        return V_CANNOT_ISSUE_COMMANDS;
    return dispatch->submit(dispatch->context, &command);
}

static v_error
fifo_triangles(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, unsigned opcode, unsigned type)
{
    v_u32 vertices[3][16], count = 1;
    unsigned words = ov_vertex_bytes(type) / 4, i, a = 0, b = 1, c = 2;
    v_error result;

    if (!words || words > sizeof(vertices[0]) / sizeof(vertices[0][0]))
        return V_CANNOT_ISSUE_COMMANDS;
    if (opcode == RR_FIFO_TRISTRIP || opcode == RR_FIFO_TRIFAN) {
        if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &count))
            return V_CANNOT_ISSUE_COMMANDS;
        if (opcode == RR_FIFO_TRIFAN) {
            if (count < 3)
                return V_CANNOT_ISSUE_COMMANDS;
            count -= 2;
        }
    }
    if (!count || !read_words(reader, V_WORD_FIFO_PORT, vertices[a], words)
        || !read_words(reader, V_WORD_FIFO_PORT, vertices[b], words))
        return V_CANNOT_ISSUE_COMMANDS;
    for (i = 0; i < count; ++i) {
        unsigned previous = b;

        if (!read_words(reader, V_WORD_FIFO_PORT, vertices[c], words))
            return V_CANNOT_ISSUE_COMMANDS;
        if (opcode == RR_FIFO_TRISTRIP && (i & 1))
            result = emit_triangle(dispatch, type, vertices[b], vertices[a], vertices[c]);
        else
            result = emit_triangle(dispatch, type, vertices[a], vertices[b], vertices[c]);
        if (result != V_SUCCESS)
            return result;
        if (opcode == RR_FIFO_TRISTRIP) {
            previous = a;
            a = b;
        }
        b = c;
        c = previous;
    }
    return V_SUCCESS;
}

static int
read_line_vertex(struct rr_fifo_reader *reader, v_u32 *vertex, unsigned words, int packed)
{
    v_u32 coord;

    if (!packed)
        return read_words(reader, V_WORD_FIFO_PORT, vertex, words);
    if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &coord))
        return 0;
    vertex[0] = coord & 0xffff0000UL;
    vertex[1] = coord << 16;
    return 1;
}

static v_error
fifo_segments(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, unsigned opcode, unsigned type)
{
    v_u32 vertices[2][16], count = 1;
    unsigned i, words, inclusive = 1;
    int packed = opcode == RR_FIFO_INTLINE || opcode == RR_FIFO_INTPOLYLINE;

    if (packed) {
        inclusive = type;
        if (inclusive > 1)
            return V_CANNOT_ISSUE_COMMANDS;
        type = V_FIFO_XY;
    }
    words = ov_vertex_bytes(type) / 4;
    if (!words || words > sizeof(vertices[0]) / sizeof(vertices[0][0]))
        return V_CANNOT_ISSUE_COMMANDS;
    if ((opcode == RR_FIFO_INTPOLYLINE || opcode == RR_FIFO_POLYLINE)
        && (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &count) || !count))
        return V_CANNOT_ISSUE_COMMANDS;
    if (!read_line_vertex(reader, vertices[0], words, packed))
        return V_CANNOT_ISSUE_COMMANDS;
    for (i = 0; i < count; ++i) {
        struct rr_command command = { RR_DRAW_SEGMENT, NULL, { 0 } };
        v_u32 *a = vertices[i & 1];
        v_u32 *b = opcode == RR_FIFO_DOT ? a : vertices[(i & 1) ^ 1];
        v_error result;

        if ((b != a && !read_line_vertex(reader, b, words, packed))
            || !ov_triangle_from_vertices(&command.value.segment.triangle, type, a, b, b))
            return V_CANNOT_ISSUE_COMMANDS;
        command.value.segment.last_pixel = i == count - 1 && inclusive;
        command.value.segment.antialias = opcode == RR_FIFO_AAEDGE ? 2 : opcode == RR_FIFO_AALINE;
        result = dispatch->submit(dispatch->context, &command);
        if (result != V_SUCCESS)
            return result;
    }
    return V_SUCCESS;
}

static v_error
emit_pair(const struct rr_fifo_dispatch *dispatch, const ov_triangle *triangles)
{
    struct rr_command command = { RR_DRAW_TRIANGLE, NULL, { 0 } };
    v_error result;

    command.value.triangle = triangles[0];
    result = dispatch->submit(dispatch->context, &command);
    if (result != V_SUCCESS)
        return result;
    command.value.triangle = triangles[1];
    return dispatch->submit(dispatch->context, &command);
}

static v_error
fifo_quad(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, unsigned opcode, unsigned type)
{
    ov_triangle triangles[2];
    v_u32 first[16], second[16], width, height;
    unsigned words = ov_vertex_bytes(type) / 4;
    int result;

    if (!words || words > sizeof(first) / sizeof(first[0]))
        return V_CANNOT_ISSUE_COMMANDS;
    if (opcode == RR_FIFO_SPAN) {
        if (!read_words(reader, V_WORD_FIFO_PORT, first, words)
            || !read_words(reader, V_WORD_FIFO_PORT, second, words))
            return V_CANNOT_ISSUE_COMMANDS;
        result = ov_span_from_vertices(triangles, type, first, second);
        if (result == 2)
            return V_SUCCESS;
    } else {
        if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &width))
            return V_CANNOT_ISSUE_COMMANDS;
        height = width;
        if ((opcode == RR_FIFO_RECTANGLE && !rr_fifo_word(reader, V_WORD_FIFO_PORT, &height))
            || !read_words(reader, V_WORD_FIFO_PORT, first, words))
            return V_CANNOT_ISSUE_COMMANDS;
        result = ov_rectangle_from_vertex(triangles, type, first, ov_signed_word((unsigned) width),
                                          ov_signed_word((unsigned) height));
    }
    return result ? emit_pair(dispatch, triangles) : V_CANNOT_ISSUE_COMMANDS;
}

static v_error
fifo_blit(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, unsigned opcode)
{
    struct rr_command command = { RR_RASTER_FILL, NULL, { 0 } };
    ov_blit *bounds = &command.value.rectangle.bounds;
    v_u32 coordinates[3] = { 0 };

    if (!read_words(reader, V_WORD_FIFO_PORT, coordinates, opcode == RR_FIFO_BITBLT ? 3 : 2))
        return V_CANNOT_ISSUE_COMMANDS;
    if (opcode == RR_FIFO_BITBLT)
        command.kind = RR_RASTER_BLIT;
    bounds->dst_x = (unsigned) (coordinates[0] >> 16);
    bounds->dst_y = (unsigned) (coordinates[0] & 0xffffUL);
    bounds->width = (unsigned) (coordinates[1] >> 16);
    bounds->height = (unsigned) (coordinates[1] & 0xffffUL);
    bounds->src_x = (unsigned) (coordinates[2] >> 16);
    bounds->src_y = (unsigned) (coordinates[2] & 0xffffUL);
    return dispatch->submit(dispatch->context, &command);
}

static int
has_words(const struct rr_fifo_reader *reader, unsigned count)
{
    unsigned segment, offset = reader->offset;

    for (segment = reader->segment; segment < reader->end; ++segment) {
        unsigned available = reader->commands[segment].value.fifo.count - offset;

        if (count <= available)
            return 1;
        count -= available;
        offset = 0;
    }
    return count == 0;
}

static v_error
payload_workspace(const struct rr_fifo_dispatch *dispatch, unsigned count, v_u32 **words)
{
    struct rr_fifo_workspace *work = dispatch->workspace;

    if (count > work->capacity) {
        HANDLE heap;
        v_u32 *grown;

        if (!dispatch->validating || count > INT_MAX / sizeof(*grown))
            return V_CANNOT_ISSUE_COMMANDS;
        heap = GetProcessHeap();
        grown = work->words ? HeapReAlloc(heap, 0, work->words, count * sizeof(*grown))
                            : HeapAlloc(heap, 0, count * sizeof(*grown));
        if (!grown)
            return V_ALLOC_FAILED;
        work->words = grown;
        work->capacity = count;
    }
    *words = work->words;
    return V_SUCCESS;
}

static v_error
emit_host(const struct rr_fifo_dispatch *dispatch, struct rr_fifo_reader *reader, struct rr_command *command,
          unsigned port, unsigned count)
{
    v_u32 *words;
    v_error status;

    if (!count)
        return V_SUCCESS;
    if (count > INT_MAX / sizeof(*words) || !has_words(reader, count))
        return V_CANNOT_ISSUE_COMMANDS;
    status = payload_workspace(dispatch, count, &words);
    if (status != V_SUCCESS)
        return status;
    if (!read_words(reader, port, words, count))
        return V_CANNOT_ISSUE_COMMANDS;
    command->value.host.data = words;
    return dispatch->submit(dispatch->context, command);
}

static v_error
fifo_host_rectangle(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch,
                    unsigned opcode, unsigned type)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };
    struct rr_host_rectangle *rect = &command.value.host;
    v_u32 words[6];
    unsigned header_words = 2;

    if (opcode == RR_FIFO_COMPOSITE) {
        if (type != V_PIXFMT_8888)
            return V_CANNOT_ISSUE_COMMANDS;
        header_words = 6;
    } else {
        if (type)
            return V_CANNOT_ISSUE_COMMANDS;
        if (opcode == RR_FIFO_WARP)
            header_words = 4;
        else if (opcode == RR_FIFO_BITBLT_MEM)
            header_words = 3;
    }
    if (!read_words(reader, V_WORD_FIFO_PORT, words, header_words))
        return V_CANNOT_ISSUE_COMMANDS;
    rect->x = (unsigned) (words[0] >> 16);
    rect->y = (unsigned) (words[0] & 0xffffUL);
    rect->width = (unsigned) (words[1] >> 16);
    rect->height = (unsigned) (words[1] & 0xffffUL);
    rect->memory = NULL;
    switch (opcode) {
        case RR_FIFO_WARP:
            rect->kind = RR_HOST_WARP;
            rect->pixel_bytes = 8;
            rect->pitch = rect->width * 8;
            rect->u = words[2];
            rect->v = words[3];
            break;
        case RR_FIFO_COMPOSITE:
            rect->kind = RR_HOST_COMPOSITE;
            rect->pixel_bytes = 4;
            rect->pitch = rect->width * 4;
            rect->u = words[2];
            rect->v = words[3];
            rect->u_end = words[4];
            rect->v_end = words[5];
            break;
        case RR_FIFO_BITBLT_MEM:
            if (words[2] != 1 && words[2] != 2 && words[2] != 4)
                return V_CANNOT_ISSUE_COMMANDS;
            rect->kind = RR_HOST_BITBLT;
            rect->pixel_bytes = words[2];
            rect->pitch = rect->width * 4;
            rect->width = rect->pitch / rect->pixel_bytes;
            break;
        default:
            rect->kind = RR_HOST_LOOKUP;
            rect->pixel_bytes = 1;
            rect->pitch = (rect->width + 3u) & ~3u;
            break;
    }
    if (!rect->width || !rect->height)
        return V_SUCCESS;
    if (rect->width > OV_RASTER_PIXEL_LIMIT || rect->height > OV_RASTER_PIXEL_LIMIT)
        return V_CANNOT_ISSUE_COMMANDS;
    return emit_host(dispatch, reader, &command, V_WORD_FIFO_PORT, rect->pitch / 4 * rect->height);
}

static v_error
fifo_particles(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };
    struct rr_host_rectangle *rect = &command.value.host;
    v_u32 count;

    if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &count) || count > OV_RASTER_PIXEL_LIMIT)
        return V_CANNOT_ISSUE_COMMANDS;
    rect->kind = RR_HOST_PARTICLES;
    rect->width = (unsigned) count;
    rect->height = 1;
    rect->pitch = (unsigned) count * 16;
    rect->pixel_bytes = 16;
    return emit_host(dispatch, reader, &command, V_WORD_FIFO_PORT, (unsigned) count * 4);
}

static v_error
fifo_qspans(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };
    struct rr_host_rectangle *rect = &command.value.host;
    struct rr_fifo_reader scan = *reader;
    v_u32 word, attributes[5];
    unsigned count = 0;
    v_error result;

    if (!read_words(&scan, V_WORD_FIFO_PORT, attributes, 4))
        return V_CANNOT_ISSUE_COMMANDS;
    for (;;) {
        if (!rr_fifo_word(&scan, V_WORD_FIFO_PORT, &word))
            return V_CANNOT_ISSUE_COMMANDS;
        if (word == 0x80000000UL)
            break;
        if (++count > OV_RASTER_PIXEL_LIMIT || !read_words(&scan, V_WORD_FIFO_PORT, attributes, 5))
            return V_CANNOT_ISSUE_COMMANDS;
    }
    if (!count) {
        *reader = scan;
        return V_SUCCESS;
    }
    rect->kind = RR_HOST_QSPANS;
    rect->width = count;
    rect->height = 1;
    rect->pitch = 16 + count * 24;
    rect->pixel_bytes = 24;
    result = emit_host(dispatch, reader, &command, V_WORD_FIFO_PORT, 4 + count * 6);
    *reader = scan;
    return result;
}

static v_error
fifo_palette(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };
    struct rr_host_rectangle *rect = &command.value.host;
    v_u32 range;
    v_u32 entries[256];

    if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &range))
        return V_CANNOT_ISSUE_COMMANDS;
    rect->kind = RR_HOST_PALETTE;
    rect->x = (unsigned) (range >> 16);
    rect->width = (unsigned) (range & 0xffffUL);
    rect->height = 1;
    rect->pitch = rect->width * 4;
    rect->pixel_bytes = 4;
    if (!rect->width)
        return V_SUCCESS;
    if (rect->x >= 256 || rect->width > 256 - rect->x
        || !read_words(reader, V_WORD_FIFO_PORT, entries, rect->width))
        return V_CANNOT_ISSUE_COMMANDS;
    rect->data = entries;
    return dispatch->submit(dispatch->context, &command);
}

static unsigned
read_sprite(struct rr_fifo_reader *reader, unsigned port, v_u32 address, unsigned capacity,
            v_u32 *words, unsigned limit)
{
    unsigned used = 0, count = 0;

    while (count < limit) {
        unsigned length, gap, storage, i;
        v_u32 record;

        if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &record))
            return 0;
        if (words)
            words[count] = record;
        ++count;
        length = (unsigned) (record & 0xffffUL);
        if (!length)
            return count;
        gap = (unsigned) (record >> 16);
        if (gap > capacity - used || length > capacity - used - gap)
            return 0;
        used += gap;
        storage = (((address + used) & 3u) + length + 3u) / 4;
        if (storage > limit - count)
            return 0;
        for (i = 0; i < storage; ++i) {
            if (!rr_fifo_word(reader, port, &record))
                return 0;
            if (words)
                words[count] = record;
            ++count;
        }
        used += length;
    }
    return 0;
}

static v_error
fifo_sprite(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };
    struct rr_host_rectangle *rect = &command.value.host;
    struct rr_fifo_reader scan;
    v_u32 meta[2], *words;
    v_surface *surface;
    unsigned bytes, capacity, count, port;
    v_error status;

    if (!read_words(reader, V_WORD_FIFO_PORT, meta, 2))
        return V_CANNOT_ISSUE_COMMANDS;
    command.group = openrredline_resolve_address(dispatch->handle, meta[0], &rect->y, &rect->x);
    if (!command.group)
        return V_CANNOT_ISSUE_COMMANDS;
    surface = openrredline_surface(command.group);
    bytes = ov_color_bytes((unsigned) meta[1]);
    if (!bytes || bytes != ov_color_bytes((unsigned) surface->pixel_fmt))
        return V_CANNOT_ISSUE_COMMANDS;
    capacity = (unsigned) (surface->width * surface->height) * bytes - rect->x;
    port = bytes == 1 ? V_BYTE_FIFO_PORT : V_SHORT_FIFO_PORT;
    scan = *reader;
    count = read_sprite(&scan, port, meta[0], capacity, NULL, INT_MAX / sizeof(*words));
    if (!count)
        return V_CANNOT_ISSUE_COMMANDS;
    status = payload_workspace(dispatch, count, &words);
    if (status != V_SUCCESS)
        return status;
    rect->kind = RR_HOST_SPRITE;
    rect->width = 1;
    rect->height = 1;
    rect->pitch = count * 4;
    rect->pixel_bytes = bytes;
    rect->u = (unsigned) meta[0];
    rect->data = words;
    if (read_sprite(reader, port, meta[0], capacity, words, count) != count)
        return V_CANNOT_ISSUE_COMMANDS;
    return dispatch->submit(dispatch->context, &command);
}

v_error
rr_fifo_packet(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, v_u32 header)
{
    struct rr_command command = { RR_INITIALIZE_STATE, NULL, { 0 } };
    unsigned opcode = (unsigned) (header & 0xfffUL), type = (unsigned) (header >> 16);
    v_u32 words[2];

    if (header & 0xf000UL)
        return register_state(reader, dispatch, (unsigned) header);
    switch (opcode) {
        case RR_FIFO_CONTEXT_INIT:
        case RR_FIFO_WAIT_DISPLAY:
            if (type)
                return V_CANNOT_ISSUE_COMMANDS;
            command.kind = opcode == RR_FIFO_CONTEXT_INIT ? RR_INITIALIZE_STATE : RR_WAIT_DISPLAY;
            break;
        case RR_FIFO_DISPLAY:
        case RR_FIFO_STEREO_DISPLAY:
            if (type || !read_words(reader, V_WORD_FIFO_PORT, words, opcode == RR_FIFO_STEREO_DISPLAY ? 2 : 1))
                return V_CANNOT_ISSUE_COMMANDS;
            if (!bind_plane(dispatch->handle, &command, words[opcode == RR_FIFO_STEREO_DISPLAY]))
                return V_CANNOT_ISSUE_COMMANDS;
            command.kind = RR_DISPLAY_BASE;
            if (opcode == RR_FIFO_STEREO_DISPLAY) {
                unsigned even = command.value.plane.index;
                unsigned odd, offset;
                v_buffer_group group = openrredline_resolve_address(dispatch->handle, words[0], &odd, &offset);

                if (!group || offset)
                    return V_CANNOT_ISSUE_COMMANDS;
                command.kind = RR_STEREO_BASE;
                command.value.stereo.odd_group = group;
                command.value.stereo.even_index = even;
                command.value.stereo.odd_index = odd;
            }
            break;
        case RR_FIFO_FRAME_MARKER:
            if (type != 0x5a3c || !read_words(reader, V_WORD_FIFO_PORT, words, 2) || words[0] != 0xa5c31697UL)
                return V_CANNOT_ISSUE_COMMANDS;
            command.kind = RR_FRAME_MARKER;
            command.value.setting = (unsigned) words[1];
            break;
        case RR_FIFO_DOT:
        case RR_FIFO_LINE:
        case RR_FIFO_POLYLINE:
        case RR_FIFO_INTLINE:
        case RR_FIFO_INTPOLYLINE:
        case RR_FIFO_AALINE:
        case RR_FIFO_AAEDGE:
            return fifo_segments(reader, dispatch, opcode, type);
        case RR_FIFO_SPAN:
        case RR_FIFO_SQUARE:
        case RR_FIFO_RECTANGLE:
            return fifo_quad(reader, dispatch, opcode, type);
        case RR_FIFO_AFFINE: {
            ov_triangle triangles[2];
            v_u32 packet[10];
            int result;

            if (type || !read_words(reader, V_WORD_FIFO_PORT, packet, 10))
                return V_CANNOT_ISSUE_COMMANDS;
            result = rr_affine_triangles(triangles, packet);
            if (result == 2)
                return V_SUCCESS;
            return result ? emit_pair(dispatch, triangles) : V_CANNOT_ISSUE_COMMANDS;
        }
        case RR_FIFO_TRI_FILL:
            if (type)
                return V_CANNOT_ISSUE_COMMANDS;
            type = V_FIFO_XY;
            /* Fall through. */
        case RR_FIFO_TRIANGLE:
        case RR_FIFO_TRISTRIP:
        case RR_FIFO_TRIFAN:
            return fifo_triangles(reader, dispatch, opcode, type);
        case RR_FIFO_BITBLT:
        case RR_FIFO_BITFILL:
            return type ? V_CANNOT_ISSUE_COMMANDS : fifo_blit(reader, dispatch, opcode);
        case RR_FIFO_WARP:
        case RR_FIFO_COMPOSITE:
        case RR_FIFO_BITBLT_MEM:
        case RR_FIFO_LOOKUP:
            return fifo_host_rectangle(reader, dispatch, opcode, type);
        case RR_FIFO_PARTICLES:
            return type ? V_CANNOT_ISSUE_COMMANDS : fifo_particles(reader, dispatch);
        case RR_FIFO_QSPAN:
            return type ? V_CANNOT_ISSUE_COMMANDS : fifo_qspans(reader, dispatch);
        case RR_FIFO_PALETTE:
            return type ? V_CANNOT_ISSUE_COMMANDS : fifo_palette(reader, dispatch);
        case RR_FIFO_MEM_WRITE_SPRITE:
            return type ? V_CANNOT_ISSUE_COMMANDS : fifo_sprite(reader, dispatch);
        default:
            return V_CANNOT_ISSUE_COMMANDS;
    }
    return dispatch->submit(dispatch->context, &command);
}
