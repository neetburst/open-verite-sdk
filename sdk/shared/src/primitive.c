/* SPDX-License-Identifier: MIT */
#include <limits.h>

#include <openverite/primitive.h>

enum vertex_color {
    VERTEX_FLAT, VERTEX_INTENSITY, VERTEX_COMPONENTS, VERTEX_BGR, VERTEX_RGB
};

enum {
    VERTEX_ALPHA = 1, VERTEX_FOG = 2, VERTEX_Z = 4, VERTEX_UV = 8, VERTEX_Q = 16
};

struct vertex_layout {
    unsigned char color, fields, words;
};

/* Indexed by FIFO vertex code. Codes 26 and 27 are reserved here. */
static const struct vertex_layout layouts[] = {
    { VERTEX_FLAT, 0, 0 },
    { VERTEX_FLAT, 0, 2 },
    { VERTEX_FLAT, VERTEX_UV, 4 },
    { VERTEX_FLAT, VERTEX_UV | VERTEX_Q, 5 },
    { VERTEX_INTENSITY, VERTEX_UV | VERTEX_Q, 6 },
    { VERTEX_FLAT, VERTEX_FOG | VERTEX_UV | VERTEX_Q, 6 },
    { VERTEX_FLAT, VERTEX_Z | VERTEX_UV | VERTEX_Q, 6 },
    { VERTEX_COMPONENTS, VERTEX_FOG, 6 },
    { VERTEX_COMPONENTS, VERTEX_Z, 6 },
    { VERTEX_INTENSITY, VERTEX_FOG | VERTEX_UV | VERTEX_Q, 7 },
    { VERTEX_INTENSITY, VERTEX_Z | VERTEX_UV | VERTEX_Q, 7 },
    { VERTEX_COMPONENTS, VERTEX_ALPHA | VERTEX_FOG | VERTEX_UV | VERTEX_Q, 10 },
    { VERTEX_COMPONENTS, VERTEX_ALPHA | VERTEX_Z | VERTEX_UV | VERTEX_Q, 10 },
    { VERTEX_BGR, VERTEX_FOG, 4 },
    { VERTEX_BGR, VERTEX_Z, 4 },
    { VERTEX_BGR, VERTEX_ALPHA | VERTEX_FOG | VERTEX_UV | VERTEX_Q, 8 },
    { VERTEX_BGR, VERTEX_ALPHA | VERTEX_Z | VERTEX_UV | VERTEX_Q, 8 },
    { VERTEX_RGB, VERTEX_FOG, 4 },
    { VERTEX_RGB, VERTEX_Z, 4 },
    { VERTEX_RGB, VERTEX_ALPHA | VERTEX_FOG | VERTEX_UV | VERTEX_Q, 8 },
    { VERTEX_RGB, VERTEX_ALPHA | VERTEX_Z | VERTEX_UV | VERTEX_Q, 8 },
    { VERTEX_INTENSITY, VERTEX_Z | VERTEX_UV, 6 },
    { VERTEX_COMPONENTS, VERTEX_ALPHA | VERTEX_FOG | VERTEX_Z | VERTEX_UV | VERTEX_Q, 11 },
    { VERTEX_BGR, VERTEX_ALPHA | VERTEX_FOG | VERTEX_Z | VERTEX_UV | VERTEX_Q, 9 },
    { VERTEX_RGB, VERTEX_ALPHA | VERTEX_FOG | VERTEX_Z | VERTEX_UV | VERTEX_Q, 9 },
    { VERTEX_RGB, VERTEX_UV | VERTEX_Q, 6 },
    { VERTEX_FLAT, 0, 0 },
    { VERTEX_FLAT, 0, 0 },
    { VERTEX_RGB, 0, 3 },
};

unsigned
ov_vertex_bytes(unsigned type)
{
    return type < sizeof(layouts) / sizeof(*layouts) ? 4u * layouts[type].words : 0;
}

int
ov_vertex_q_offset(unsigned type)
{
    unsigned bytes = ov_vertex_bytes(type);

    return bytes && (layouts[type].fields & VERTEX_Q) ? (int) bytes - 4 : -1;
}

void
ov_q_normalize(unsigned *a, unsigned *b, unsigned *c)
{
    unsigned *outputs[3];
    unsigned significand[3], exponent[3], i, highest = 0;

    if (!a || !b || !c)
        return;
    outputs[0] = a;
    outputs[1] = b;
    outputs[2] = c;
    for (i = 0; i < 3; ++i) {
        unsigned word = *outputs[i];
        unsigned e = (word >> 23) & 255u;

        significand[i] = (word & 0x7fffffu) | (e ? 0x800000u : 0u);
        if ((word >> 31) || e == 255u)
            significand[i] = 0;
        exponent[i] = e ? e : 1;
        if (significand[i] && exponent[i] > highest)
            highest = exponent[i];
    }
    for (i = 0; i < 3; ++i) {
        unsigned shift = highest - exponent[i];
        *outputs[i] = shift < 24 ? significand[i] >> shift : 0;
    }
}

int
ov_signed_word(unsigned word)
{
    return word <= INT_MAX ? (int) word : -1 - (int) (UINT_MAX - word);
}

static unsigned
load_word(const unsigned char *bytes)
{
    return (unsigned) bytes[0] | ((unsigned) bytes[1] << 8)
           | ((unsigned) bytes[2] << 16) | ((unsigned) bytes[3] << 24);
}

int
ov_triangle_valid(const ov_triangle *triangle)
{
    unsigned i;

    for (i = 0; i < 3; ++i) {
        ov_point point = triangle->points[i];
        if (point.x < -OV_RASTER_COORD_LIMIT || point.x > OV_RASTER_COORD_LIMIT ||
            point.y < -OV_RASTER_COORD_LIMIT || point.y > OV_RASTER_COORD_LIMIT)
            return 0;
    }
    return !triangle->has_q || triangle->q[0] || triangle->q[1] || triangle->q[2];
}

int
ov_sprite_walk(const void *stream, unsigned bytes, unsigned base, unsigned capacity,
               ov_sprite_write write, void *context)
{
    const unsigned char *input = stream;
    unsigned cursor = 0, target = 0;

    if (!stream || bytes < 4)
        return 0;
    while (bytes - cursor >= 4) {
        unsigned record = load_word(input + cursor);
        unsigned length = record & 0xffffu;
        unsigned distance = record >> 16;
        unsigned padding, storage;

        cursor += 4;
        if (!length)
            return cursor == bytes;
        if (distance > capacity - target || length > capacity - target - distance)
            return 0;
        target += distance;
        padding = (base + target) & 3u;
        storage = (padding + length + 3u) & ~3u;
        if (storage > bytes - cursor)
            return 0;
        if (write)
            write(context, target, input + cursor + padding, length);
        target += length;
        cursor += storage;
    }
    return 0;
}

static unsigned
vertex_word(const unsigned char **bytes)
{
    unsigned value = load_word(*bytes);
    *bytes += 4;
    return value;
}

static int
vertex_fixed(const unsigned char **bytes)
{
    return ov_signed_word(vertex_word(bytes));
}

int
ov_triangle_from_vertices(ov_triangle *triangle, unsigned type,
                          const void *a, const void *b, const void *c)
{
    const unsigned char *vertices[3];
    const struct vertex_layout *layout;
    unsigned i;

    if (!ov_vertex_bytes(type) || !a || !b || !c)
        return 0;
    layout = &layouts[type];
    vertices[0] = a;
    vertices[1] = b;
    vertices[2] = c;
    triangle->shaded = layout->color != VERTEX_FLAT;
    triangle->has_alpha = (layout->fields & VERTEX_ALPHA) != 0;
    triangle->has_fog = (layout->fields & VERTEX_FOG) != 0;
    triangle->has_z = (layout->fields & VERTEX_Z) != 0;
    triangle->has_uv = (layout->fields & VERTEX_UV) != 0;
    triangle->has_q = (layout->fields & VERTEX_Q) != 0;
    for (i = 0; i < 3; ++i) {
        const unsigned char *data = vertices[i];
        unsigned red, green, blue, rgb = 0;

        switch (layout->color) {
            case VERTEX_COMPONENTS:
                red = ov_alpha_fixed(vertex_fixed(&data));
                green = ov_alpha_fixed(vertex_fixed(&data));
                blue = ov_alpha_fixed(vertex_fixed(&data));
                rgb = (red << 16) | (green << 8) | blue;
                break;
            case VERTEX_INTENSITY:
                rgb = ov_alpha_fixed(vertex_fixed(&data)) * 0x010101u;
                break;
            case VERTEX_BGR:
                rgb = ov_rgb_from_bgr(vertex_word(&data));
                break;
            case VERTEX_RGB:
                rgb = vertex_word(&data) & 0xffffffu;
                break;
        }
        triangle->rgb[i] = rgb;
        triangle->alpha[i] = triangle->has_alpha ? vertex_fixed(&data) : 0;
        triangle->fog[i] = triangle->has_fog ? vertex_fixed(&data) : 0;
        triangle->points[i].x = vertex_fixed(&data);
        triangle->points[i].y = vertex_fixed(&data);
        triangle->z[i] = triangle->has_z ? vertex_word(&data) : 0;
        triangle->uv[i].x = triangle->has_uv ? vertex_fixed(&data) : 0;
        triangle->uv[i].y = triangle->has_uv ? vertex_fixed(&data) : 0;
        triangle->q[i] = triangle->has_q ? vertex_word(&data) : 0;
    }
    return ov_triangle_valid(triangle);
}

int
ov_rectangle_from_vertex(ov_triangle triangles[2], unsigned type,
                         const void *vertex, int width, int height)
{
    ov_point origin;
    unsigned i;
    const struct vertex_layout *layout;
    unsigned char data[44];
    const unsigned char *source = vertex;

    if (!vertex || !ov_vertex_bytes(type) || width <= 0 || height <= 0
        || width > 2 * OV_RASTER_COORD_LIMIT || height > 2 * OV_RASTER_COORD_LIMIT)
        return 0;
    layout = &layouts[type];
    for (i = 0; i < 4u * layout->words; ++i)
        data[i] = source[i];
    if (layout->fields & VERTEX_Q)
        data[4u * layout->words - 4] |= 1;
    if (!ov_triangle_from_vertices(&triangles[0], type, data, data, data))
        return 0;
    origin.x = triangles[0].points[0].x - width / 2;
    origin.y = triangles[0].points[0].y - height / 2;
    for (i = 0; i < 3; ++i) {
        triangles[0].points[i] = origin;
        triangles[0].uv[i].x = i ? 65536 : 0;
        triangles[0].uv[i].y = i == 2 ? 65536 : 0;
    }
    triangles[0].has_q = 0;
    triangles[0].has_uv = 1;
    triangles[0].points[1].x += width;
    triangles[0].points[2].x += width;
    triangles[0].points[2].y += height;
    triangles[1] = triangles[0];
    triangles[1].points[1] = triangles[0].points[2];
    triangles[1].points[2].x = origin.x;
    triangles[1].uv[1] = triangles[0].uv[2];
    triangles[1].uv[2].x = 0;
    return ov_triangle_valid(&triangles[0]) && ov_triangle_valid(&triangles[1]);
}

static void
write_vertex_word(unsigned char *bytes, unsigned value)
{
    unsigned i;
    for (i = 0; i < 4; ++i)
        bytes[i] = (unsigned char) (value >> (i * 8));
}

static int
ceil_fixed(int value)
{
    return value / 65536 + (value % 65536 > 0);
}

int
ov_span_from_vertices(ov_triangle triangles[2], unsigned type, const void *start, const void *delta)
{
    const unsigned char *a = start, *b = delta;
    const struct vertex_layout *layout;
    unsigned char vertices[4][44];
    unsigned xy, i, j;
    int x0, x1, row, left, right, direction;
    unsigned z_index, q_index;

    if (!start || !delta || !ov_vertex_bytes(type))
        return 0;
    layout = &layouts[type];
    if (layout->color == VERTEX_BGR || layout->color == VERTEX_RGB)
        return 0;
    xy = layout->color == VERTEX_COMPONENTS ? 3 : layout->color == VERTEX_INTENSITY ? 1 : 0;
    xy += !!(layout->fields & VERTEX_ALPHA) + !!(layout->fields & VERTEX_FOG);
    x0 = ov_signed_word(load_word(a + 4 * xy));
    x1 = ov_signed_word(load_word(b + 4 * xy));
    row = ceil_fixed(ov_signed_word(load_word(a + 4 * (xy + 1))));
    left = ceil_fixed(x0 < x1 ? x0 : x1);
    right = ceil_fixed(x0 < x1 ? x1 : x0);
    if (left < -OV_RASTER_PIXEL_LIMIT || right > OV_RASTER_PIXEL_LIMIT
        || row < -OV_RASTER_PIXEL_LIMIT || row >= OV_RASTER_PIXEL_LIMIT)
        return 0;
    if (left == right)
        return 2;
    direction = x0 < x1 ? 1 : -1;
    z_index = (layout->fields & VERTEX_Z) ? xy + 2 : UINT_MAX;
    q_index = (layout->fields & VERTEX_Q) ? (unsigned) layout->words - 1 : UINT_MAX;
    for (i = 0; i < 4; ++i) {
        int position = i & 1 ? right : left;
        double distance = direction * (position - 0.5 - (double) x0 / 65536);
        for (j = 0; j < layout->words; ++j) {
            unsigned original = load_word(a + 4 * j);
            int slope = ov_signed_word(load_word(b + 4 * j));
            unsigned word;

            if (j == xy)
                word = (unsigned) (position * 65536);
            else if (j == xy + 1)
                word = (unsigned) ((row + (int) (i >> 1)) * 65536);
            else if (j == z_index || j == q_index) {
                double value = original + distance * slope;
                word = value < 0 ? 0 : value > UINT_MAX ? UINT_MAX : (unsigned) value;
            } else {
                double value = ov_signed_word(original) + distance * slope;
                word = (unsigned) (value < INT_MIN ? INT_MIN : value > INT_MAX ? INT_MAX : (int) value);
            }
            write_vertex_word(vertices[i] + 4 * j, word);
        }
    }
    return ov_triangle_from_vertices(&triangles[0], type, vertices[0], vertices[1], vertices[3])
           && ov_triangle_from_vertices(&triangles[1], type, vertices[0], vertices[3], vertices[2]);
}

void
ov_color_state_reset(ov_color_state *color)
{
    unsigned i;

    color->foreground = 0;
    color->format = OV_RGB565;
    color->blend = 0;
    color->src_factor = OV_BLEND_ONE;
    color->dst_factor = OV_BLEND_ZERO;
    for (i = 0; i < OV_RENDER_SETTING_COUNT; ++i)
        color->render[i] = 0;
    color->render[OV_SCISSOR_X] = 0xffffu;
    color->render[OV_SCISSOR_Y] = 0xffffu;
    color->render[OV_ALU_MODE] = 12;
    color->render[OV_PLANE_MASK] = 0xffffu;
    color->render[OV_U_MASK] = color->render[OV_V_MASK] = UINT_MAX;
    color->render[OV_U_MULTIPLIER] = color->render[OV_V_MULTIPLIER] = UINT_MAX;
    color->render[OV_PATTERN_LENGTH] = 32;
}

void
ov_color_bind_texture(ov_color_state *color, const ov_texture_binding *binding)
{
    color->render[OV_CHROMA_ENABLE] = binding->chromakey;
    color->render[OV_CHROMA_COLOR] = binding->chroma_color;
    color->render[OV_CHROMA_MASK] = binding->chroma_mask;
}

unsigned
ov_rgb_from_bgr(unsigned bgr)
{
    return ((bgr & 0xffu) << 16) | (bgr & 0xff00u) | ((bgr >> 16) & 0xffu);
}

int
ov_color_format_valid(unsigned format)
{
    return ov_color_bytes(format) != 0;
}

unsigned
ov_color_bytes(unsigned format)
{
    switch (format) {
        case OV_RGB332:
        case OV_I8:
        case OV_A8:
            return 1;
        case OV_RGB565:
        case OV_ARGB4444:
        case OV_ARGB1555:
            return 2;
        default:
            return 0;
    }
}

unsigned
ov_alpha_fixed(int value)
{
    if (value <= 0)
        return 0;
    if (value >= 255 * 65536)
        return 255;
    return (unsigned) value / 65536;
}

int
ov_texture_size_valid(unsigned width, unsigned height)
{
    return width != 0 && height != 0 && width <= OV_RASTER_PIXEL_LIMIT && height <= OV_RASTER_PIXEL_LIMIT
           && !(width & (width - 1)) && !(height & (height - 1));
}

unsigned
ov_upload_span(unsigned width, unsigned height, unsigned pitch, unsigned pixel_bytes)
{
    unsigned row_bytes;

    if (!width || !height || !pixel_bytes || pixel_bytes > 2
        || width > OV_RASTER_PIXEL_LIMIT || height > OV_RASTER_PIXEL_LIMIT)
        return 0;
    row_bytes = width * pixel_bytes;
    if (pitch < row_bytes || (height > 1 && pitch > (INT_MAX - row_bytes) / (height - 1)))
        return 0;
    return (height - 1) * pitch + row_bytes;
}

void
ov_copy_texture(unsigned short *dst, unsigned dst_pitch, const void *src,
                unsigned src_pitch, unsigned width, unsigned height, unsigned pixel_bytes)
{
    const unsigned char *source = src;
    unsigned x, y;

    for (y = 0; y < height; ++y) {
        const unsigned char *row = source + y * src_pitch;
        unsigned short *target = dst + y * dst_pitch;
        if (pixel_bytes == 1) {
            for (x = 0; x < width; ++x)
                target[x] = row[x];
        } else {
            for (x = 0; x < width; ++x)
                target[x] = (unsigned short) ((unsigned) row[x * 2] | ((unsigned) row[x * 2 + 1] << 8));
        }
    }
}

void
ov_write_pixel_row(void *destination, const unsigned short *source, unsigned width, unsigned pixel_bytes)
{
    unsigned char *bytes = destination;
    unsigned x;

    if (pixel_bytes == 1) {
        for (x = 0; x < width; ++x)
            bytes[x] = (unsigned char) source[x];
    } else {
        for (x = 0; x < width; ++x) {
            bytes[x * 2] = (unsigned char) source[x];
            bytes[x * 2 + 1] = (unsigned char) (source[x] >> 8);
        }
    }
}

void
ov_pack_nibbles(void *destination, const unsigned short *source, unsigned width)
{
    unsigned char *packed = destination;
    unsigned i;

    for (i = 0; i < width; i += 2)
        packed[i / 2] = (unsigned char) (((source[i] & 15u) << 4)
                                        | (i + 1 < width ? source[i + 1] & 15u : 0));
}

void
ov_unpack_nibbles(unsigned short *destination, const void *source, unsigned width)
{
    const unsigned char *packed = source;
    unsigned i;

    for (i = 0; i < width; ++i)
        destination[i] = (unsigned short) ((packed[i / 2] >> ((i & 1u) ? 0 : 4)) & 15u);
}

unsigned
ov_alu_value(unsigned mode, unsigned source, unsigned destination)
{
    return (~source & ~destination & (0u - (mode & 1u)))
           | (~source & destination & (0u - ((mode >> 1) & 1u)))
           | (source & ~destination & (0u - ((mode >> 2) & 1u)))
           | (source & destination & (0u - ((mode >> 3) & 1u)));
}

void
ov_blit_plane(unsigned short *pixels, unsigned width, unsigned height, const ov_blit *blit)
{
    unsigned columns, rows, x, y;
    int rightward, downward;

    if (blit->dst_x >= width || blit->src_x >= width
        || blit->dst_y >= height || blit->src_y >= height)
        return;
    columns = width - (blit->dst_x > blit->src_x ? blit->dst_x : blit->src_x);
    rows = height - (blit->dst_y > blit->src_y ? blit->dst_y : blit->src_y);
    if (columns > blit->width)
        columns = blit->width;
    if (rows > blit->height)
        rows = blit->height;

    downward = blit->dst_y > blit->src_y;
    rightward = blit->dst_y == blit->src_y && blit->dst_x > blit->src_x;
    for (y = 0; y < rows; ++y) {
        unsigned line = downward ? rows - y - 1 : y;
        const unsigned short *source = pixels + (blit->src_y + line) * width + blit->src_x;
        unsigned short *target = pixels + (blit->dst_y + line) * width + blit->dst_x;

        for (x = 0; x < columns; ++x) {
            unsigned column = rightward ? columns - x - 1 : x;
            unsigned s = source[column], d = target[column];
            target[column] = (unsigned short) ov_alu_value(blit->alu, s, d);
        }
    }
}

int
ov_triangle_from_stream(ov_triangle *triangle, unsigned type,
                        const void *vertices, unsigned index, int fan)
{
    const unsigned char *bytes = vertices;
    unsigned stride = ov_vertex_bytes(type);
    unsigned first = fan ? 0 : index;
    unsigned second;

    if (!bytes || !stride || index > (unsigned) INT_MAX / stride - 3)
        return 0;
    second = index + 1;
    /* A strip changes winding at each vertex. Keep the assembled triangles
       consistently oriented for renderers with winding-dependent state. */
    if (!fan && (index & 1u)) {
        first = index + 1;
        second = index;
    }
    return ov_triangle_from_vertices(triangle, type, bytes + first * stride,
                                     bytes + second * stride, bytes + (index + 2) * stride);
}
