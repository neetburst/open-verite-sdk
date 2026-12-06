/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_COMMANDS_H
#define OPENRREDLINE_COMMANDS_H

#include <openrredline/redline.h>
#include <openverite/primitive.h>

enum rr_command_kind {
    RR_INITIALIZE_STATE,
    RR_SET_DESTINATION,
    RR_SET_TEXTURE,
    RR_SET_TEXTURE_BASIC,
    RR_SET_TEXTURE_BASE,
    RR_SET_DESTINATION_BASE,
    RR_SET_DEPTH_BASE,
    RR_SET_DEPTH_BUFFER,
    RR_SET_TEXTURE_PALETTE,
    RR_SET_CLAMP,
    RR_SET_COMPONENT,
    RR_SET_BUFFER_FORMAT,
    RR_SET_BUFFER_STRIDE,
    RR_SET_DEPTH_MODE,
    RR_SET_DEPTH_WRITE,
    RR_SET_DEPTH_VALUE,
    RR_UPLOAD,
    RR_MEMORY_FILL,
    RR_SET_SOURCE_FUNCTION,
    RR_SET_COLOR,
    RR_SET_ALPHA,
    RR_SET_BLEND_ENABLE,
    RR_SET_BLEND_SRC,
    RR_SET_BLEND_DST,
    RR_SET_RENDER_SETTING,
    RR_FILL_RECTANGLE,
    RR_RASTER_FILL,
    RR_BLIT,
    RR_RASTER_BLIT,
    RR_SWAP_DISPLAY,
    RR_FRAME_MARKER,
    RR_DISPLAY_BASE,
    RR_STEREO_BASE,
    RR_WAIT_DISPLAY,
    RR_DRAW_TRIANGLE,
    RR_DRAW_SEGMENT,
    RR_DRAW_HOST,
    RR_FIFO_SEGMENT
};

enum rr_plane_role {
    RR_SOURCE_PLANE,
    RR_DESTINATION_PLANE,
    RR_DEPTH_PLANE
};

enum rr_host_kind {
    RR_HOST_BITBLT,
    RR_HOST_LOOKUP,
    RR_HOST_WARP,
    RR_HOST_PALETTE,
    RR_HOST_COMPOSITE,
    RR_HOST_PARTICLES,
    RR_HOST_QSPANS,
    RR_HOST_SPRITE
};

struct rr_fill {
    unsigned index;
    unsigned x, y, width, height;
    unsigned short pixel;
};

struct rr_surface_layout {
    unsigned width, height, format;
};

struct rr_upload {
    unsigned width, height, pitch;
    unsigned index, offset, target_pitch, format, pixel;
    const void *data;
    v_memory memory;
    struct rr_surface_layout layout;
};

struct rr_raster_rectangle {
    ov_blit bounds;
    unsigned index;
    unsigned foreground, background, pattern, length, offset;
    unsigned pattern_mode;
};

struct rr_host_rectangle {
    enum rr_host_kind kind;
    unsigned x, y, width, height, pitch, pixel_bytes;
    unsigned u, v, u_end, v_end;
    const void *data;
    v_memory memory;
};

struct rr_command {
    enum rr_command_kind kind;
    v_buffer_group group;
    union {
        unsigned argb;
        unsigned setting;
        struct rr_fill fill;
        struct rr_upload upload;
        ov_texture_binding texture;
        struct {
            ov_texture_binding binding;
            struct rr_surface_layout layout;
            unsigned bgr, no_pad;
            unsigned palette[16];
        } texture_attributes;
        struct {
            unsigned start, count, format;
            unsigned entries[16];
        } texture_palette;
        struct {
            enum ov_render_setting kind;
            unsigned value;
        } render;
        struct {
            ov_blit operation;
            unsigned index;
        } blit;
        struct rr_raster_rectangle rectangle;
        struct rr_host_rectangle host;
        struct {
            unsigned index, role;
            unsigned stride, format, masks, umult, vmult;
        } plane;
        struct {
            v_buffer_group odd_group;
            unsigned even_index, odd_index;
        } stereo;
        struct {
            unsigned mask, value;
        } component;
        ov_triangle triangle;
        struct {
            ov_triangle triangle;
            unsigned last_pixel, antialias;
        } segment;
        struct {
            v_u32 *words;
            unsigned count, port, owned;
        } fifo;
    } value;
};

/* Private imports from verite.dll used by redline.dll. */
void *__cdecl openrredline_display_extension(const char *name);
v_surface *__cdecl openrredline_surface(v_buffer_group group);
v_buffer_group __cdecl openrredline_resolve_address(v_handle handle, v_foreignAddress address,
                                                 unsigned *index, unsigned *offset);
v_buffer_group __cdecl openrredline_resolve_texture(v_handle handle, v_foreignAddress address, unsigned *index);
v_error __cdecl openrredline_record(v_cmdbuffer *list, const struct rr_command *command);
v_error __cdecl openrredline_record_triangles(v_cmdbuffer *list, unsigned type, unsigned count,
                                             const void *verts, int fan);
v_error __cdecl openrredline_record_lines(v_cmdbuffer *list, unsigned type, unsigned count,
                                         const void *verts, int packed_xy, unsigned inclusive);
v_error __cdecl openrredline_record_pair(v_cmdbuffer *list, const ov_triangle *triangles);
vl_error openrredline_report(v_handle handle, const char *name, vl_error error);
int rr_affine_triangles(ov_triangle triangles[2], const v_u32 words[10]);

#endif
