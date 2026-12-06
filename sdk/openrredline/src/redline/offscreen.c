/* SPDX-License-Identifier: MIT */
#include <limits.h>

#include "../commands.h"

static struct rr_surface_layout
surface_layout(const v_surface *surface)
{
    struct rr_surface_layout layout;
    layout.width = (unsigned) surface->width;
    layout.height = (unsigned) surface->height;
    layout.format = (unsigned) surface->pixel_fmt;
    return layout;
}

vl_error __cdecl
VL_OpenVerite(HWND window, v_handle *handle)
{
    v_error status;

    if (!handle)
        return openrredline_report(NULL, "VL_OpenVerite", VL_PARAM_ERROR);
    status = V_CreateVerite(0, window, handle, NULL);
    return status == V_SUCCESS ? VL_SUCCESS : openrredline_report(NULL, "VL_OpenVerite", VL_OPEN_FAILED);
}

vl_error __cdecl
VL_CloseVerite(v_handle handle)
{
    return V_DestroyVerite(handle) == V_SUCCESS ? VL_SUCCESS
           : openrredline_report(handle, "VL_CloseVerite", VL_PARAM_ERROR);
}

vl_error __cdecl
VL_CreateSurface(v_handle handle, v_surface **surface,
                 v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height)
{
    v_buffer_group group;
    v_error status;

    if (!surface)
        return openrredline_report(handle, "VL_CreateSurface", VL_PARAM_ERROR);
    *surface = NULL;
    status = V_CreateBufferGroup(handle, &group, NULL, mask, count, format, width, height);
    switch (status) {
        case V_SUCCESS:
            *surface = openrredline_surface(group);
            return VL_SUCCESS;
        case V_BAD_PIXFMT:
            return openrredline_report(handle, "VL_CreateSurface", VL_BAD_PIXFMT);
        case V_ALLOC_FAILED:
            return openrredline_report(handle, "VL_CreateSurface", VL_ALLOC_FAILED);
        default:
            return openrredline_report(handle, "VL_CreateSurface", VL_PARAM_ERROR);
    }
}

vl_error __cdecl
VL_DestroySurface(v_handle handle, v_surface *surface)
{
    v_error status;

    if (!surface)
        return VL_PARAM_ERROR;
    status = V_DestroyBufferGroup(handle, surface->buffer_group);
    if (status == V_PARAM_ERROR)
        return VL_PARAM_ERROR;
    return status == V_SUCCESS ? VL_SUCCESS : VL_FAILED;
}

vl_error __cdecl
VL_PointSurface(v_handle handle, v_surface **surface, v_u32 mask, v_u32 count,
                v_u32 format, v_u32 width, v_u32 height, v_foreignAddress address)
{
    v_buffer_group group;
    v_error status;

    if (!surface)
        return VL_PARAM_ERROR;
    *surface = NULL;
    status = V_PointBufferGroup(handle, &group, NULL, mask, count, format, width, height, address);
    if (status == V_BAD_PIXFMT)
        return VL_BAD_PIXFMT;
    if (status == V_ALLOC_FAILED)
        return VL_ALLOC_FAILED;
    if (status != V_SUCCESS)
        return VL_PARAM_ERROR;
    *surface = openrredline_surface(group);
    return VL_SUCCESS;
}

static vl_error
record_status(v_error status)
{
    if (status == V_PARAM_ERROR)
        return VL_PARAM_ERROR;
    if (status == V_ALLOC_FAILED)
        return VL_ALLOC_FAILED;
    if (status == V_BAD_PIXFMT)
        return VL_BAD_PIXFMT;
    return status == V_SUCCESS ? VL_SUCCESS : VL_ADDTOCMDLIST_FAILED;
}

static vl_error
record_named(v_cmdbuffer *buffer, const struct rr_command *command, const char *name)
{
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;

    if (!buffer)
        return openrredline_report(handle, name, VL_PARAM_ERROR);
    return openrredline_report(handle, name, record_status(openrredline_record(buffer, command)));
}

#define record(buffer, command) record_named(buffer, command, __FUNCTION__)

vl_error __cdecl
VL_RestoreSurface(v_handle handle, v_surface *surface)
{
    unsigned index;
    v_buffer_group group;

    if (!handle || !surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    group = surface->buffer_group;
    for (index = 0; index < V_GetNumBuffers(group); ++index) {
        v_error status = V_RestoreBuffer(handle, group, index);
        if (status != V_SUCCESS)
            return status == V_PARAM_ERROR ? VL_PARAM_ERROR : VL_FAILED;
    }
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SwapDisplaySurface(v_cmdbuffer *buffer, v_surface *surface)
{
    struct rr_command command = { RR_SWAP_DISPLAY, NULL, { 0 } };
    v_handle handle;
    unsigned colors;

    if (!buffer || !*buffer || !surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    handle = V_GetCmdBufferHandle(*buffer);
    if (V_GetDisplayType(handle) != V_FULLSCREEN_APP)
        return VL_FULLSCREEN_MODE_ONLY;
    command.group = surface->buffer_group;
    colors = (unsigned) V_GetNumBuffers(command.group);
    if (V_GetBufferMask(command.group) & V_SURFACE_Z_BUFFER)
        --colors;
    if (!(V_GetBufferMask(command.group) & V_SURFACE_PRIMARY) || colors < 2)
        return VL_REQUIRES_BACK_BUFFER;
    return record(buffer, &command);
}

static vl_error
record_setting_named(v_cmdbuffer *buffer, enum rr_command_kind kind, unsigned value, const char *name)
{
    struct rr_command command = { RR_SET_COLOR, NULL, { 0 } };

    command.kind = kind;
    command.value.setting = value;
    return record_named(buffer, &command, name);
}

#define record_setting(buffer, kind, value) record_setting_named(buffer, kind, value, __FUNCTION__)

vl_error __cdecl
VL_ContextInit(v_cmdbuffer *buffer)
{
    const struct rr_command command = { RR_INITIALIZE_STATE, NULL, { 0 } };
    return record(buffer, &command);
}

vl_error __cdecl
VL_InstallDstBuffer(v_cmdbuffer *buffer, v_surface *surface)
{
    struct rr_command command = { RR_SET_DESTINATION, NULL, { 0 } };

    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    return record(buffer, &command);
}

vl_error __cdecl
VL_LoadBuffer(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
              v_u32 data_linebytes, v_u32 data_width, v_u32 data_height,
              v_memory data_memory, v_u32 *data_addr)
{
    struct rr_command command = { RR_UPLOAD, NULL, { 0 } };

    if (!surface || !surface->buffer_group || index >= surface->num_buffers
        || data_width > surface->width || data_height > surface->height)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    command.value.upload.index = (unsigned) index;
    command.value.upload.offset = 0;
    command.value.upload.target_pitch = 0;
    command.value.upload.format = 0;
    command.value.upload.width = (unsigned) data_width;
    command.value.upload.height = (unsigned) data_height;
    command.value.upload.pitch = (unsigned) data_linebytes;
    command.value.upload.memory = data_memory;
    command.value.upload.data = data_addr;
    command.value.upload.layout = surface_layout(surface);
    return record(buffer, &command);
}

static vl_error
record_memory(v_cmdbuffer *buffer, struct rr_command *command, v_foreignAddress address)
{
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;

    command->group = openrredline_resolve_address(handle, address, &command->value.upload.index,
                                                 &command->value.upload.offset);
    if (!command->group)
        return VL_PARAM_ERROR;
    if (!ov_color_format_valid(command->value.upload.format))
        return VL_BAD_PIXFMT;
    return record(buffer, command);
}

vl_error __cdecl
VL_MemWriteRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 destination_pitch,
                v_memory memory, v_u32 *data, v_u32 format, v_u32 source_pitch,
                v_u32 width, v_u32 height)
{
    struct rr_command command = { RR_UPLOAD, NULL, { 0 } };

    command.value.upload.target_pitch = (unsigned) destination_pitch;
    command.value.upload.memory = memory;
    command.value.upload.data = data;
    command.value.upload.format = (unsigned) format;
    command.value.upload.pitch = (unsigned) source_pitch;
    command.value.upload.width = (unsigned) width;
    command.value.upload.height = (unsigned) height;
    return record_memory(buffer, &command, address);
}

vl_error __cdecl
VL_MemWrite(v_cmdbuffer *buffer, v_foreignAddress address, v_memory memory, v_u32 *data,
            v_u32 format, v_u32 width)
{
    unsigned bytes = ov_color_bytes((unsigned) format);

    if (!bytes)
        return VL_BAD_PIXFMT;
    if (width > 0xffffffffu / bytes)
        return VL_PARAM_ERROR;
    return VL_MemWriteRect(buffer, address, width * bytes, memory, data, format, width * bytes, width, 1);
}

vl_error __cdecl
VL_MemFillRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pitch, v_u32 pixel,
               v_u32 format, v_u32 width, v_u32 height)
{
    struct rr_command command = { RR_MEMORY_FILL, NULL, { 0 } };

    command.value.upload.target_pitch = (unsigned) pitch;
    command.value.upload.pixel = (unsigned) pixel;
    command.value.upload.format = (unsigned) format;
    command.value.upload.width = (unsigned) width;
    command.value.upload.height = (unsigned) height;
    return record_memory(buffer, &command, address);
}

vl_error __cdecl
VL_MemFill(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pixel, v_u32 format, v_u32 width)
{
    unsigned bytes = ov_color_bytes((unsigned) format);

    if (!bytes)
        return VL_BAD_PIXFMT;
    if (width > 0xffffffffu / bytes)
        return VL_PARAM_ERROR;
    return VL_MemFillRect(buffer, address, width * bytes, pixel, format, width, 1);
}

vl_error __cdecl
VL_MemWriteSprite(v_cmdbuffer *buffer, v_u32 address, v_u32 format, v_u32 bytes, v_memory compressed_data)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };
    struct rr_host_rectangle sprite = { RR_HOST_SPRITE, 0, 0, 1, 1, (unsigned) bytes, 0,
                                        (unsigned) address, 0, 0, 0, NULL, compressed_data };
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;

    sprite.pixel_bytes = ov_color_bytes((unsigned) format);
    if (!sprite.pixel_bytes)
        return VL_BAD_PIXFMT;
    command.group = openrredline_resolve_address(handle, address, &sprite.y, &sprite.x);
    if (!command.group || !bytes || !compressed_data)
        return VL_PARAM_ERROR;
    command.value.host = sprite;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetSurfaceClamp(v_surface *surface, v_u32 uclamp, v_u32 vclamp)
{
    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    surface->clamp = (surface->clamp & ~(V_SURFACE_UCLAMP | V_SURFACE_VCLAMP))
                     | (uclamp ? V_SURFACE_UCLAMP : 0) | (vclamp ? V_SURFACE_VCLAMP : 0);
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SetSurfaceChromaKey(v_surface *surface, v_u32 value)
{
    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    surface->chromakey = value != 0;
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SetSurfaceChromaColor(v_surface *surface, v_u32 value)
{
    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    surface->chroma_color = value & 0xffffu;
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SetSurfaceChromaMask(v_surface *surface, v_u32 value)
{
    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    surface->chroma_mask = value & 0xffffu;
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SetSurfaceBGR(v_surface *surface, v_u32 enable)
{
    if (!surface || !surface->buffer_group || enable > 1)
        return VL_PARAM_ERROR;
    surface->bgr = enable;
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SetSurfaceColorPad(v_surface *surface, v_u32 enable)
{
    if (!surface || !surface->buffer_group || enable > 1)
        return VL_PARAM_ERROR;
    surface->color_pad = enable;
    return VL_SUCCESS;
}

static int
is_indexed_texture(v_u32 format)
{
    return format >= V_PIXFMT_4I_565 && format <= V_PIXFMT_4I_1555;
}

vl_error __cdecl
VL_SetSurfaceTexturePalette(v_surface *surface, int start, int count, v_u32 *colors)
{
    int i;

    if (!surface || !surface->buffer_group || !surface->palette || !is_indexed_texture(surface->pixel_fmt)
        || start < 0 || count < 0 || start > 16 || count > 16 - start || (count && !colors))
        return VL_PARAM_ERROR;
    for (i = 0; i < count; ++i)
        surface->palette[start + i] = colors[i];
    return VL_SUCCESS;
}

vl_error __cdecl
VL_SetTexturePalette(v_cmdbuffer *buffer, v_u32 start, v_u32 count, v_u32 *colors, v_u32 format)
{
    struct rr_command command = { RR_SET_TEXTURE_PALETTE, NULL, { 0 } };
    unsigned i;

    if (!is_indexed_texture(format))
        return VL_BAD_PIXFMT;
    if (start > 16 || count > 16 - start || (count && !colors))
        return VL_PARAM_ERROR;
    command.value.texture_palette.start = (unsigned) start;
    command.value.texture_palette.count = (unsigned) count;
    command.value.texture_palette.format = (unsigned) format - 4;
    for (i = 0; i < count; ++i)
        command.value.texture_palette.entries[i] = (unsigned) colors[i];
    return record(buffer, &command);
}

static void
record_texture_layout(struct rr_command *command, const v_surface *surface)
{
    unsigned i;
    command->value.texture_attributes.layout = surface_layout(surface);
    if (is_indexed_texture(surface->pixel_fmt))
        for (i = 0; i < 16; ++i)
            command->value.texture_attributes.palette[i] =
                surface->palette ? (unsigned) surface->palette[i] : 0;
}

vl_error __cdecl
VL_InstallTextureMap(v_cmdbuffer *buffer, v_surface *surface)
{
    struct rr_command command = { RR_SET_TEXTURE, NULL, { 0 } };

    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    command.value.texture_attributes.binding.clamp = (unsigned) surface->clamp;
    command.value.texture_attributes.binding.chromakey = (unsigned) surface->chromakey;
    command.value.texture_attributes.binding.chroma_color = (unsigned) surface->chroma_color;
    command.value.texture_attributes.binding.chroma_mask = (unsigned) surface->chroma_mask;
    command.value.texture_attributes.bgr = surface->bgr != 0;
    command.value.texture_attributes.no_pad = surface->color_pad == 0;
    record_texture_layout(&command, surface);
    return record(buffer, &command);
}

vl_error __cdecl
VL_InstallTextureMapBasic(v_cmdbuffer *buffer, v_surface *surface)
{
    struct rr_command command = { RR_SET_TEXTURE_BASIC, NULL, { 0 } };

    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    record_texture_layout(&command, surface);
    return record(buffer, &command);
}

vl_error __cdecl
VL_InstallZBuffer(v_cmdbuffer *buffer, v_surface *surface)
{
    struct rr_command command = { RR_SET_DEPTH_BUFFER, NULL, { 0 } };

    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    return record(buffer, &command);
}

vl_error __cdecl
VL_FillBuffer(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
              v_u32 x, v_u32 y, v_u32 width, v_u32 height, v_u32 value)
{
    struct rr_command command = { RR_FILL_RECTANGLE, NULL, { 0 } };

    if (!surface || !surface->buffer_group)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    command.value.fill.index = (unsigned) index;
    command.value.fill.x = (unsigned) x;
    command.value.fill.y = (unsigned) y;
    command.value.fill.width = (unsigned) width;
    command.value.fill.height = (unsigned) height;
    command.value.fill.pixel = (unsigned short) value;
    return record(buffer, &command);
}

vl_error __cdecl
VL_CopyBuffer(v_cmdbuffer *buffer, v_surface *surface, v_u32 index, v_u32 alu_mode,
              v_u16 dst_x, v_u16 dst_y, v_u16 width, v_u16 height, v_u16 src_x, v_u16 src_y)
{
    struct rr_command command = { RR_BLIT, NULL, { 0 } };

    if (!surface || !surface->buffer_group || alu_mode > V_ALUMODE_ONE)
        return VL_PARAM_ERROR;
    command.group = surface->buffer_group;
    command.value.blit.operation.dst_x = dst_x;
    command.value.blit.operation.dst_y = dst_y;
    command.value.blit.operation.src_x = src_x;
    command.value.blit.operation.src_y = src_y;
    command.value.blit.operation.width = width;
    command.value.blit.operation.height = height;
    command.value.blit.operation.alu = (unsigned) alu_mode;
    command.value.blit.index = (unsigned) index;
    return record(buffer, &command);
}

static vl_error
record_fill(v_cmdbuffer *buffer, v_surface *surface, unsigned index,
            const struct rr_raster_rectangle *rectangle)
{
    struct rr_command command = { RR_RASTER_FILL, NULL, { 0 } };

    if (surface && (!surface->buffer_group || index >= surface->num_buffers))
        return VL_PARAM_ERROR;
    command.group = surface ? surface->buffer_group : NULL;
    command.value.rectangle = *rectangle;
    command.value.rectangle.index = index;
    return record(buffer, &command);
}

vl_error __cdecl
VL_Bitblt(v_cmdbuffer *buffer, v_u16 dst_x, v_u16 dst_y, v_u16 width, v_u16 height,
          v_u16 src_x, v_u16 src_y)
{
    struct rr_command command = { RR_RASTER_BLIT, NULL, { 0 } };

    command.value.rectangle.bounds.dst_x = dst_x;
    command.value.rectangle.bounds.dst_y = dst_y;
    command.value.rectangle.bounds.src_x = src_x;
    command.value.rectangle.bounds.src_y = src_y;
    command.value.rectangle.bounds.width = width;
    command.value.rectangle.bounds.height = height;
    return record(buffer, &command);
}

vl_error __cdecl
VL_Bitfill(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    const struct rr_raster_rectangle rectangle = { { x, y, 0, 0, width, height, 0 }, 0, 0, 0, 0, 0, 0, 0 };
    return record_fill(buffer, NULL, 0, &rectangle);
}

static vl_error
bitfill_surface(v_cmdbuffer *buffer, v_surface *surface, v_u32 index, const ov_blit *bounds,
                v_u32 foreground, v_u32 background, v_u32 pattern, v_u32 length, v_u32 offset,
                unsigned mode)
{
    struct rr_raster_rectangle rectangle = { 0 };

    if (!surface || (mode && (!length || length > 32 || offset >= length)))
        return VL_PARAM_ERROR;
    rectangle.bounds = *bounds;
    rectangle.foreground = (unsigned) foreground | 0xff000000u;
    rectangle.background = (unsigned) background | 0xff000000u;
    rectangle.pattern = (unsigned) pattern;
    rectangle.length = (unsigned) length;
    rectangle.offset = (unsigned) offset;
    rectangle.pattern_mode = mode;
    return record_fill(buffer, surface, (unsigned) index, &rectangle);
}

vl_error __cdecl
VL_BitfillNoPat(v_cmdbuffer *buffer, v_surface *surface, v_u32 index, v_u32 foreground,
               v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    const ov_blit bounds = { x, y, 0, 0, width, height, 0 };
    return bitfill_surface(buffer, surface, index, &bounds, foreground, 0, 0, 0, 0, 0);
}

vl_error __cdecl
VL_BitfillPatTransparent(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
                         v_u32 foreground, v_u32 pattern, v_u32 length, v_u32 offset,
                         v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    const ov_blit bounds = { x, y, 0, 0, width, height, 0 };
    return bitfill_surface(buffer, surface, index, &bounds, foreground, 0, pattern, length, offset, 1);
}

vl_error __cdecl
VL_BitfillPatOpaque(v_cmdbuffer *buffer, v_surface *surface, v_u32 index, v_u32 foreground,
                    v_u32 background, v_u32 pattern, v_u32 length, v_u32 offset,
                    v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    const ov_blit bounds = { x, y, 0, 0, width, height, 0 };
    return bitfill_surface(buffer, surface, index, &bounds, foreground, background, pattern, length, offset, 2);
}

vl_error __cdecl
VL_SetFGColorARGB(v_cmdbuffer *buffer, v_u32 argb)
{
    struct rr_command command = { RR_SET_COLOR, NULL, { 0 } };

    command.value.argb = (unsigned) argb;
    return record(buffer, &command);
}

static unsigned
argb_from_abgr(unsigned abgr)
{
    return (abgr & 0xff000000u) | ov_rgb_from_bgr(abgr);
}

vl_error __cdecl
VL_SetFGColorABGR(v_cmdbuffer *buffer, v_u32 abgr)
{
    return VL_SetFGColorARGB(buffer, argb_from_abgr((unsigned) abgr));
}

vl_error __cdecl
VL_SetSrcFunc(v_cmdbuffer *buffer, v_u32 src_func)
{
    if (src_func > V_SRCFUNC_MODULATE)
        return VL_PARAM_ERROR;
    return record_setting(buffer, RR_SET_SOURCE_FUNCTION, (unsigned) src_func);
}

vl_error __cdecl
VL_SetA(v_cmdbuffer *buffer, v_u32 a)
{
    return record_setting(buffer, RR_SET_ALPHA, ov_alpha_fixed(ov_signed_word((unsigned) a)));
}

vl_error __cdecl
VL_SetBlendEnable(v_cmdbuffer *buffer, v_u32 blend_enable)
{
    if (blend_enable > V_BLEND_ENABLE)
        return VL_PARAM_ERROR;
    return record_setting(buffer, RR_SET_BLEND_ENABLE, (unsigned) blend_enable);
}

vl_error __cdecl
VL_SetBlendSrcFunc(v_cmdbuffer *buffer, v_u32 blend_src_func)
{
    if (blend_src_func > V_BLENDSRCALPHASATINV)
        return VL_PARAM_ERROR;
    return record_setting(buffer, RR_SET_BLEND_SRC, (unsigned) blend_src_func);
}

vl_error __cdecl
VL_SetBlendDstFunc(v_cmdbuffer *buffer, v_u32 blend_dst_func)
{
    if (blend_dst_func > V_BLEND1)
        return VL_PARAM_ERROR;
    return record_setting(buffer, RR_SET_BLEND_DST, (unsigned) blend_dst_func);
}

static vl_error
record_render_named(v_cmdbuffer *buffer, enum ov_render_setting setting, v_u32 value, const char *name)
{
    struct rr_command command = { RR_SET_RENDER_SETTING, NULL, { 0 } };

    command.value.render.kind = setting;
    command.value.render.value = (unsigned) value;
    return record_named(buffer, &command, name);
}

#define record_render_setting(buffer, setting, value) record_render_named(buffer, setting, value, __FUNCTION__)

#define RR_SETTING_FUNCTION(name, setting, max) \
vl_error __cdecl name(v_cmdbuffer *buffer, v_u32 value) \
{ \
    if (value > (v_u32) (max)) \
        return VL_PARAM_ERROR; \
    return record_render_setting(buffer, setting, (unsigned) value); \
}

RR_SETTING_FUNCTION(VL_SetALUMode, OV_ALU_MODE, V_ALUMODE_ONE)
RR_SETTING_FUNCTION(VL_SetPMask, OV_PLANE_MASK, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetPat, OV_PATTERN, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetPatOffset, OV_PATTERN_OFFSET, 31)
RR_SETTING_FUNCTION(VL_SetPatOpaque, OV_PATTERN_OPAQUE, 1)
RR_SETTING_FUNCTION(VL_SetPatEnable, OV_PATTERN_ENABLE, 1)
RR_SETTING_FUNCTION(VL_SetBGColorARGB, OV_BACKGROUND_COLOR, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetDstColorARGB, OV_DST_COLOR, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetDstRdDisable, OV_DST_READ_DISABLE, 1)
RR_SETTING_FUNCTION(VL_SetDstBGR, OV_DST_BGR, 1)
RR_SETTING_FUNCTION(VL_SetSrcBGR, OV_SRC_BGR, 1)
RR_SETTING_FUNCTION(VL_SetSrcColorNoPad, OV_SRC_NO_PAD, 1)
RR_SETTING_FUNCTION(VL_SetSwapUV, OV_SWAP_UV, 1)
RR_SETTING_FUNCTION(VL_SetYUV2RGB, OV_YUV_TO_RGB, 1)
RR_SETTING_FUNCTION(VL_SetU, OV_DRAW_U, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetV, OV_DRAW_V, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetSOffset, OV_U_OFFSET, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetTOffset, OV_V_OFFSET, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetUMask, OV_U_MASK, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetVMask, OV_V_MASK, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetUMultiplier, OV_U_MULTIPLIER, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetVMultiplier, OV_V_MULTIPLIER, 0xffffffffu)
RR_SETTING_FUNCTION(VL_SetZScissorEnable, OV_Z_SCISSOR, 1)

#undef RR_SETTING_FUNCTION

vl_error __cdecl
VL_SetPatLength(v_cmdbuffer *buffer, v_u32 value)
{
    if (!value || value > 32)
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_PATTERN_LENGTH, (unsigned) value);
}

vl_error __cdecl
VL_SetBGColorABGR(v_cmdbuffer *buffer, v_u32 abgr)
{
    return VL_SetBGColorARGB(buffer, argb_from_abgr((unsigned) abgr));
}

vl_error __cdecl
VL_SetDstColorABGR(v_cmdbuffer *buffer, v_u32 abgr)
{
    return VL_SetDstColorARGB(buffer, argb_from_abgr((unsigned) abgr));
}

static vl_error
record_component(v_cmdbuffer *buffer, unsigned value, unsigned shift)
{
    struct rr_command command = { RR_SET_COMPONENT, NULL, { 0 } };

    command.value.component.mask = 0xffu << shift;
    command.value.component.value = ov_alpha_fixed(ov_signed_word(value)) << shift;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetR(v_cmdbuffer *buffer, v_u32 value)
{
    return record_component(buffer, (unsigned) value, 16);
}

vl_error __cdecl
VL_SetG(v_cmdbuffer *buffer, v_u32 value)
{
    return record_component(buffer, (unsigned) value, 8);
}

vl_error __cdecl
VL_SetB(v_cmdbuffer *buffer, v_u32 value)
{
    return record_component(buffer, (unsigned) value, 0);
}

static vl_error
record_clamp(v_cmdbuffer *buffer, unsigned bit, unsigned enable)
{
    struct rr_command command = { RR_SET_CLAMP, NULL, { 0 } };

    if (enable > 1)
        return VL_PARAM_ERROR;
    command.value.component.mask = bit;
    command.value.component.value = enable ? bit : 0;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetUClamp(v_cmdbuffer *buffer, v_u32 enable)
{
    return record_clamp(buffer, OV_CLAMP_U, (unsigned) enable);
}

vl_error __cdecl
VL_SetVClamp(v_cmdbuffer *buffer, v_u32 enable)
{
    return record_clamp(buffer, OV_CLAMP_V, (unsigned) enable);
}

static vl_error
record_base(v_cmdbuffer *buffer, struct rr_command *command, v_u32 address)
{
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;
    unsigned offset = 0;

    if (command->kind == RR_SET_TEXTURE_BASE)
        command->group = openrredline_resolve_texture(handle, address, &command->value.plane.index);
    else
        command->group = openrredline_resolve_address(handle, address, &command->value.plane.index, &offset);
    if (!command->group || offset)
        return VL_PARAM_ERROR;
    return record(buffer, command);
}

vl_error __cdecl
VL_SetDisplayBase(v_cmdbuffer *buffer, v_foreignAddress address)
{
    struct rr_command command = { RR_DISPLAY_BASE, NULL, { 0 } };

    if (!buffer || !*buffer)
        return VL_PARAM_ERROR;
    if (V_GetDisplayType(V_GetCmdBufferHandle(*buffer)) != V_FULLSCREEN_APP)
        return VL_FULLSCREEN_MODE_ONLY;
    return record_base(buffer, &command, address);
}

vl_error __cdecl
VL_SetStereoDisplayBase(v_cmdbuffer *buffer, v_foreignAddress even_address, v_foreignAddress odd_address)
{
    struct rr_command command = { RR_STEREO_BASE, NULL, { 0 } };
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;
    unsigned even_offset, odd_offset;

    if (!handle)
        return VL_PARAM_ERROR;
    if (V_GetDisplayType(handle) != V_FULLSCREEN_APP)
        return VL_FULLSCREEN_MODE_ONLY;
    command.group = openrredline_resolve_address(handle, even_address, &command.value.stereo.even_index, &even_offset);
    command.value.stereo.odd_group = openrredline_resolve_address(handle, odd_address,
                                                                 &command.value.stereo.odd_index, &odd_offset);
    if (!command.group || !command.value.stereo.odd_group || even_offset || odd_offset)
        return VL_PARAM_ERROR;
    return record(buffer, &command);
}

vl_error __cdecl
VL_WaitForDisplaySwitch(v_cmdbuffer *buffer)
{
    const struct rr_command command = { RR_WAIT_DISPLAY, NULL, { 0 } };

    if (!buffer || !*buffer)
        return VL_PARAM_ERROR;
    if (V_GetDisplayType(V_GetCmdBufferHandle(*buffer)) != V_FULLSCREEN_APP)
        return VL_FULLSCREEN_MODE_ONLY;
    return record(buffer, &command);
}

vl_error __cdecl
VL_FrameMarker(v_cmdbuffer *buffer, int frame_number)
{
    return record_setting(buffer, RR_FRAME_MARKER, (unsigned) frame_number);
}

vl_error __cdecl
VL_SetSrcBase(v_cmdbuffer *buffer, v_u32 address)
{
    struct rr_command command = { RR_SET_TEXTURE_BASE, NULL, { 0 } };
    command.value.plane.stride = 0;
    return record_base(buffer, &command, address);
}

vl_error __cdecl
VL_SetDstBase(v_cmdbuffer *buffer, v_u32 address)
{
    struct rr_command command = { RR_SET_DESTINATION_BASE, NULL, { 0 } };
    return record_base(buffer, &command, address);
}

vl_error __cdecl
VL_SetZBase(v_cmdbuffer *buffer, v_u32 address)
{
    struct rr_command command = { RR_SET_DEPTH_BASE, NULL, { 0 } };
    return record_base(buffer, &command, address);
}

static vl_error
record_stride(v_cmdbuffer *buffer, enum rr_plane_role role, v_u32 stride)
{
    struct rr_command command = { RR_SET_BUFFER_STRIDE, NULL, { 0 } };
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;

    command.value.plane.stride = (unsigned) V_Linebytes(handle, stride);
    if (!command.value.plane.stride)
        return VL_PARAM_ERROR;
    command.value.plane.role = role;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetSrcStride(v_cmdbuffer *buffer, v_u32 stride)
{
    return record_stride(buffer, RR_SOURCE_PLANE, stride);
}

vl_error __cdecl
VL_SetDstStride(v_cmdbuffer *buffer, v_u32 stride)
{
    return record_stride(buffer, RR_DESTINATION_PLANE, stride);
}

vl_error __cdecl
VL_SetZStride(v_cmdbuffer *buffer, v_u32 stride)
{
    return record_stride(buffer, RR_DEPTH_PLANE, stride);
}

static vl_error
record_format(v_cmdbuffer *buffer, enum rr_plane_role role, v_u32 format)
{
    struct rr_command command = { RR_SET_BUFFER_FORMAT, NULL, { 0 } };

    if (format && !ov_color_format_valid((unsigned) format)
        && (role != RR_SOURCE_PLANE || !is_indexed_texture(format)))
        return VL_BAD_PIXFMT;
    command.value.plane.role = role;
    command.value.plane.format = (unsigned) format;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetSrcFmt(v_cmdbuffer *buffer, v_u32 format)
{
    return record_format(buffer, RR_SOURCE_PLANE, format);
}

vl_error __cdecl
VL_SetDstFmt(v_cmdbuffer *buffer, v_u32 format)
{
    return record_format(buffer, RR_DESTINATION_PLANE, format);
}

vl_error __cdecl
VL_SetCurrentTexture(v_cmdbuffer *buffer, v_u32 address, v_u32 stride, v_u16 vmask, v_u16 umask,
                     v_u32 umult, v_u32 vmult)
{
    struct rr_command command = { RR_SET_TEXTURE_BASE, NULL, { 0 } };
    v_handle handle = buffer && *buffer ? V_GetCmdBufferHandle(*buffer) : NULL;

    command.value.plane.stride = (unsigned) V_Linebytes(handle, stride);
    if (!command.value.plane.stride)
        return VL_PARAM_ERROR;
    command.value.plane.masks = ((unsigned) umask << 16) | vmask;
    command.value.plane.umult = (unsigned) umult;
    command.value.plane.vmult = (unsigned) vmult;
    return record_base(buffer, &command, address);
}

vl_error __cdecl
VL_SetSrcFilter(v_cmdbuffer *buffer, v_u32 src_filter)
{
    if (src_filter > V_SRCFILTER_BILINEAR)
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_FILTER, src_filter);
}

vl_error __cdecl
VL_SetScissorX(v_cmdbuffer *buffer, v_u32 value)
{
    return record_render_setting(buffer, OV_SCISSOR_X, value);
}

vl_error __cdecl
VL_SetScissorY(v_cmdbuffer *buffer, v_u32 value)
{
    return record_render_setting(buffer, OV_SCISSOR_Y, value);
}

vl_error __cdecl
VL_SetChromaKey(v_cmdbuffer *buffer, v_u32 enable)
{
    if (enable > V_CHROMAKEY_ENABLE)
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_CHROMA_ENABLE, enable);
}

vl_error __cdecl
VL_SetChromaColor(v_cmdbuffer *buffer, v_u32 color, v_u32 format)
{
    if (!ov_color_format_valid((unsigned) format))
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_CHROMA_COLOR, color & 0xffffu);
}

vl_error __cdecl
VL_SetChromaMask(v_cmdbuffer *buffer, v_u32 mask, v_u32 format)
{
    if (!ov_color_format_valid((unsigned) format))
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_CHROMA_MASK, mask & 0xffffu);
}

vl_error __cdecl
VL_SetFogEnable(v_cmdbuffer *buffer, v_u32 enable)
{
    if (enable > V_FOG_ENABLE)
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_FOG_ENABLE, enable);
}

vl_error __cdecl
VL_SetFogColorRGB(v_cmdbuffer *buffer, v_u32 color)
{
    return record_render_setting(buffer, OV_FOG_COLOR, color & 0xffffffu);
}

vl_error __cdecl
VL_SetFogColorBGR(v_cmdbuffer *buffer, v_u32 color)
{
    return record_render_setting(buffer, OV_FOG_COLOR, ov_rgb_from_bgr((unsigned) color));
}

vl_error __cdecl
VL_SetF(v_cmdbuffer *buffer, v_u32 f)
{
    return record_render_setting(buffer, OV_FOG_FACTOR, ov_alpha_fixed(ov_signed_word((unsigned) f)));
}

vl_error __cdecl
VL_SetDitherEnable(v_cmdbuffer *buffer, v_u32 enable)
{
    if (enable > V_DITHER_ENABLE)
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_DITHER_ENABLE, enable);
}

vl_error __cdecl
VL_SetDitherOffset(v_cmdbuffer *buffer, v_u32 offset)
{
    return record_render_setting(buffer, OV_DITHER_OFFSET, offset & 0x33u);
}

vl_error __cdecl
VL_SetTranspReject(v_cmdbuffer *buffer, v_u32 enable)
{
    if (enable > 1)
        return VL_PARAM_ERROR;
    return record_render_setting(buffer, OV_ALPHA_REJECT, enable);
}

vl_error __cdecl
VL_SetAlphaThreshold(v_cmdbuffer *buffer, v_u8 threshold)
{
    return record_render_setting(buffer, OV_ALPHA_THRESHOLD, threshold);
}

vl_error __cdecl
VL_SetZBufMode(v_cmdbuffer *buffer, v_u32 mode)
{
    struct rr_command command = { RR_SET_DEPTH_MODE, NULL, { 0 } };

    if (mode > V_ZBUFMODE_GE)
        return VL_PARAM_ERROR;
    command.value.setting = (unsigned) mode;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetZBufWrMode(v_cmdbuffer *buffer, v_u32 enable)
{
    struct rr_command command = { RR_SET_DEPTH_WRITE, NULL, { 0 } };

    if (enable > V_ZBUFWRMODE_ENABLE)
        return VL_PARAM_ERROR;
    command.value.setting = (unsigned) enable;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetZ(v_cmdbuffer *buffer, v_u32 z)
{
    struct rr_command command = { RR_SET_DEPTH_VALUE, NULL, { 0 } };

    command.value.setting = (unsigned) z;
    return record(buffer, &command);
}

v_u32 __cdecl
VL_VertexSize(v_u32 v_type)
{
    return ov_vertex_bytes((unsigned) v_type);
}

vl_error __cdecl
VL_QOffset(v_u32 v_type)
{
    return ov_vertex_q_offset((unsigned) v_type);
}

void __cdecl
VL_QNormalize(v_u32 *q0, v_u32 *q1, v_u32 *q2)
{
    unsigned a, b, c;

    if (!q0 || !q1 || !q2)
        return;
    a = (unsigned) *q0;
    b = (unsigned) *q1;
    c = (unsigned) *q2;
    ov_q_normalize(&a, &b, &c);
    *q0 = a;
    *q1 = b;
    *q2 = c;
}

static vl_error
record_segment(v_cmdbuffer *buffer, unsigned type, const void *first, const void *last,
               unsigned inclusive, unsigned antialias)
{
    struct rr_command command = { RR_DRAW_SEGMENT, NULL, { 0 } };

    if (!ov_triangle_from_vertices(&command.value.segment.triangle, type, first, last, last))
        return VL_PARAM_ERROR;
    command.value.segment.last_pixel = inclusive;
    command.value.segment.antialias = antialias;
    return record(buffer, &command);
}

vl_error __cdecl
VL_Dot(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *vertex)
{
    return record_segment(buffer, (unsigned) v_type, vertex, vertex, 1, 0);
}

vl_error __cdecl
VL_Line(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *first, v_u32 *last)
{
    return record_segment(buffer, (unsigned) v_type, first, last, 1, 0);
}

vl_error __cdecl
VL_AALine(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *first, v_u32 *last)
{
    return record_segment(buffer, (unsigned) v_type, first, last, 1, 1);
}

vl_error __cdecl
VL_AAEdge(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *first, v_u32 *last)
{
    return record_segment(buffer, (unsigned) v_type, first, last, 1, 2);
}

vl_error __cdecl
VL_Polyline(v_cmdbuffer *buffer, v_u32 v_type, v_u32 count, v_u32 *vertices)
{
    return record_status(openrredline_record_lines(buffer, (unsigned) v_type, (unsigned) count, vertices, 0, 1));
}

vl_error __cdecl
VL_IntLine(v_cmdbuffer *buffer, v_u32 inclusive, v_u16 x0, v_u16 y0, v_u16 x1, v_u16 y1)
{
    v_u32 points[2];

    points[0] = V_FIFO_PACK_XY(x0, y0);
    points[1] = V_FIFO_PACK_XY(x1, y1);
    return VL_IntPolyline(buffer, inclusive, 1, points);
}

vl_error __cdecl
VL_IntPolyline(v_cmdbuffer *buffer, v_u32 inclusive, v_u32 count, v_u32 *vertices)
{
    if (inclusive > 1)
        return VL_PARAM_ERROR;
    return record_status(openrredline_record_lines(buffer, V_FIFO_XY, (unsigned) count, vertices, 1,
                                                    (unsigned) inclusive));
}

vl_error __cdecl
VL_Rectangle(v_cmdbuffer *buffer, v_u32 v_type, v_u32 width, v_u32 height, v_u32 *vertex)
{
    ov_triangle triangles[2];

    if (!ov_rectangle_from_vertex(triangles, (unsigned) v_type, vertex,
                                  ov_signed_word((unsigned) width), ov_signed_word((unsigned) height)))
        return VL_PARAM_ERROR;
    return record_status(openrredline_record_pair(buffer, triangles));
}

vl_error __cdecl
VL_Square(v_cmdbuffer *buffer, v_u32 v_type, v_u32 side, v_u32 *vertex)
{
    return VL_Rectangle(buffer, v_type, side, side, vertex);
}

vl_error __cdecl
VL_Span(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *start, v_u32 *delta)
{
    ov_triangle triangles[2];
    int result = ov_span_from_vertices(triangles, (unsigned) v_type, start, delta);

    if (!buffer || !*buffer || !result)
        return VL_PARAM_ERROR;
    return result == 2 ? VL_SUCCESS : record_status(openrredline_record_pair(buffer, triangles));
}

static vl_error
record_host(v_cmdbuffer *buffer, const struct rr_host_rectangle *host)
{
    struct rr_command command = { RR_DRAW_HOST, NULL, { 0 } };

    if (!buffer || !*buffer)
        return VL_PARAM_ERROR;
    if (!host->width || !host->height)
        return VL_SUCCESS;
    if (!host->memory && !host->data)
        return VL_PARAM_ERROR;
    command.value.host = *host;
    return record(buffer, &command);
}

vl_error __cdecl
VL_SetPalette(v_cmdbuffer *buffer, v_u16 start, v_u16 count, v_u32 *colors)
{
    const struct rr_host_rectangle host = { RR_HOST_PALETTE, start, 0, count, 1, count * 4u, 4,
                                            0, 0, 0, 0, colors, NULL };

    if (!buffer || !*buffer || (unsigned) start + count > 256)
        return VL_PARAM_ERROR;
    return count ? record_host(buffer, &host) : VL_SUCCESS;
}

vl_error __cdecl
VL_BitbltMem(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
             v_byte_swap pixel_format, v_memory memory, v_u32 *pixels)
{
    struct rr_host_rectangle host = { 0 };

    if (pixel_format == V_BYTE_FIFO_PORT)
        host.pixel_bytes = 1;
    else if (pixel_format == V_SHORT_FIFO_PORT)
        host.pixel_bytes = 2;
    else if (pixel_format == V_WORD_FIFO_PORT)
        host.pixel_bytes = 4;
    else
        return VL_PARAM_ERROR;
    host.kind = RR_HOST_BITBLT;
    host.x = x;
    host.y = y;
    host.height = height;
    host.pitch = (width * host.pixel_bytes + 3u) & ~3u;
    host.width = host.pitch / host.pixel_bytes;
    host.memory = memory;
    host.data = pixels;
    return record_host(buffer, &host);
}

vl_error __cdecl
VL_Lookup(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
          v_memory memory, v_u32 *indices)
{
    struct rr_host_rectangle host = { RR_HOST_LOOKUP, x, y, width, height,
                                      (width + 3u) & ~3u, 1, 0, 0, 0, 0, indices, memory };
    return record_host(buffer, &host);
}

vl_error __cdecl
VL_Warp(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
        v_u32 u, v_u32 v, v_memory texture_coordinates)
{
    struct rr_host_rectangle host = { RR_HOST_WARP, x, y, width, height, width * 8u, 8,
                                      (unsigned) u, (unsigned) v, 0, 0, NULL, texture_coordinates };
    return record_host(buffer, &host);
}

vl_error __cdecl
VL_CompositeRect(v_cmdbuffer *buffer, v_u16 format, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                 v_u32 u, v_u32 v, v_u32 u_end, v_u32 v_end, v_memory colors)
{
    const struct rr_host_rectangle host = { RR_HOST_COMPOSITE, x, y, width, height, width * 4u, 4,
                                            (unsigned) u, (unsigned) v, (unsigned) u_end, (unsigned) v_end,
                                            NULL, colors };
    if (format != V_PIXFMT_8888)
        return VL_BAD_PIXFMT;
    return record_host(buffer, &host);
}

vl_error __cdecl
VL_Particles(v_cmdbuffer *buffer, v_u32 count, v_memory data)
{
    const struct rr_host_rectangle host = { RR_HOST_PARTICLES, 0, 0, (unsigned) count, 1,
                                            (unsigned) count * 16, 16, 0, 0, 0, 0, NULL, data };
    return record_host(buffer, &host);
}

vl_error __cdecl
VL_QSpan(v_cmdbuffer *buffer, v_u32 count, v_memory data)
{
    const struct rr_host_rectangle host = { RR_HOST_QSPANS, 0, 0, (unsigned) count, 1,
                                            16 + (unsigned) count * 24, 24, 0, 0, 0, 0, NULL, data };
    return record_host(buffer, &host);
}

vl_error __cdecl
VL_Affine(v_cmdbuffer *buffer, v_u32 x, v_u32 y, v_u32 u, v_u32 v,
          v_u32 width, v_u32 height, v_u32 dudx, v_u32 dvdx, v_u32 dudy, v_u32 dvdy)
{
    const v_u32 packet[] = { x, y, u, v, width, height, dudx, dvdx, dudy, dvdy };
    ov_triangle triangles[2];
    int result;

    if (!buffer || !*buffer)
        return VL_PARAM_ERROR;
    result = rr_affine_triangles(triangles, packet);
    if (!result)
        return VL_PARAM_ERROR;
    return result == 2 ? VL_SUCCESS : record_status(openrredline_record_pair(buffer, triangles));
}

vl_error __cdecl
VL_Triangle(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *a, v_u32 *b, v_u32 *c)
{
    struct rr_command command = { RR_DRAW_TRIANGLE, NULL, { 0 } };

    if (!buffer || !*buffer ||
        !ov_triangle_from_vertices(&command.value.triangle, (unsigned) v_type, a, b, c))
        return VL_PARAM_ERROR;
    return record(buffer, &command);
}

vl_error __cdecl
VL_TriangleNormQ(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *a, v_u32 *b, v_u32 *c)
{
    v_u32 vertices[3][11];
    int byte_offset = VL_QOffset(v_type);
    unsigned i, words = (unsigned) VL_VertexSize(v_type) / 4;

    if (byte_offset < 0)
        return VL_Triangle(buffer, v_type, a, b, c);
    if (!a || !b || !c || words > 11)
        return VL_PARAM_ERROR;
    for (i = 0; i < words; ++i) {
        vertices[0][i] = a[i];
        vertices[1][i] = b[i];
        vertices[2][i] = c[i];
    }
    i = (unsigned) byte_offset / 4;
    VL_QNormalize(&vertices[0][i], &vertices[1][i], &vertices[2][i]);
    return VL_Triangle(buffer, v_type, vertices[0], vertices[1], vertices[2]);
}

vl_error __cdecl
VL_Tristrip(v_cmdbuffer *buffer, v_u32 v_type, v_u32 tri_count, v_u32 *verts)
{
    if (!buffer)
        return VL_PARAM_ERROR;
    return record_status(openrredline_record_triangles(buffer, (unsigned) v_type,
                                                       (unsigned) tri_count, verts, 0));
}

vl_error __cdecl
VL_Trifan(v_cmdbuffer *buffer, v_u32 v_type, v_u32 vert_count, v_u32 *verts)
{
    if (!buffer || vert_count < 3)
        return VL_PARAM_ERROR;
    return record_status(openrredline_record_triangles(buffer, (unsigned) v_type,
                                                       (unsigned) vert_count - 2, verts, 1));
}

vl_error __cdecl
VL_TriangleFill(v_cmdbuffer *buffer, v_u32 x0, v_u32 y0,
                v_u32 x1, v_u32 y1, v_u32 x2, v_u32 y2)
{
    struct rr_command command = { RR_DRAW_TRIANGLE, NULL, { 0 } };

    command.value.triangle.points[0].x = ov_signed_word((unsigned) x0);
    command.value.triangle.points[0].y = ov_signed_word((unsigned) y0);
    command.value.triangle.points[1].x = ov_signed_word((unsigned) x1);
    command.value.triangle.points[1].y = ov_signed_word((unsigned) y1);
    command.value.triangle.points[2].x = ov_signed_word((unsigned) x2);
    command.value.triangle.points[2].y = ov_signed_word((unsigned) y2);
    command.value.triangle.shaded = 0;
    command.value.triangle.has_uv = 0;
    command.value.triangle.has_q = 0;
    command.value.triangle.has_z = 0;
    command.value.triangle.has_alpha = 0;
    command.value.triangle.has_fog = 0;
    return record(buffer, &command);
}
