/* SPDX-License-Identifier: MIT */
#include <limits.h>

#include "../commands.h"
#include "board.h"
#include "error.h"
#include "fifo.h"

#define RR_VRAM_FIRST 0x40000UL

struct rr_draw_state {
    v_buffer_group destination, texture, depth;
    unsigned destination_index, texture_index, depth_index;
    unsigned texture_view_width;
    unsigned format[2], stride[3];
    unsigned clamp, src_func;
    unsigned depth_mode, depth_write, depth_value;
    unsigned short texture_palette[16];
    ov_color_state color;
};

struct _v_verite {
    struct rr_board *board;
    v_buffer_group groups;
    v_cmdbuffer buffers;
    v_memory memory;
    struct rr_draw_state draw;
    v_cmdbuffer pending_head, pending_tail;
    unsigned active_callbacks;
    unsigned released_views;
    HWND window;
    v_u32 display_type;
    v_u32 user_private;
    v_u32 sync_command;
    LONG window_style;
    RECT window_rect;
    DEVMODEA previous_mode;
    unsigned display_width, display_height, display_linebytes;
    v_buffer_group displayed_group;
    unsigned displayed_index;
    unsigned display_palette[256];
    v_buffer_group stereo_group[2];
    unsigned stereo_index[2], stereo_frame;
};

struct rr_plane_access {
    v_buffer_group borrower;
    void *host_pixels;
    HDC dc;
    HBITMAP image;
    HGDIOBJ previous_image;
};

struct _v_buffer_group {
    v_handle owner;
    v_buffer_group next;
    v_surface surface;
    unsigned width, height, count, has_depth, format;
    unsigned slots[3];
    unsigned short *pixels;
    v_u32 texture_palette[16];
    v_buffer_group backing;
    unsigned first_plane, views;
    int released;
    v_foreignAddress board_base;
    struct rr_plane_access access[3];
};

struct _v_cmdbuffer {
    v_handle owner;
    v_cmdbuffer next;
    unsigned count, capacity, used;
    unsigned dma_capacity, dma_used;
    struct rr_command *commands;
    v_u32 *command_words;
    unsigned raw_used;
    v_cmdbuffer pending_next;
    v_error completion;
    v_cmdbuffer_callback callback;
    int pending, in_callback;
};

static v_error finish_submissions(v_handle handle);
static void stop_stereo(v_handle handle);
static int is_color_plane(v_buffer_group group, v_u32 index);
static void collect_released_views(v_handle handle);

static int
indexed_texture(unsigned format)
{
    return format >= V_PIXFMT_4I_565 && format <= V_PIXFMT_4I_1555;
}

static unsigned
surface_row_bytes(unsigned format, unsigned width)
{
    return indexed_texture(format) ? (width + 1) / 2 : width * ov_color_bytes(format);
}
static LONG display_mode_busy;
static v_handle display_mode_owner;

struct _v_memory {
    v_handle owner;
    v_memory next;
    unsigned size;
    v_u32 *data;
    int owned, locked;
};

static void *
allocate(SIZE_T bytes)
{
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, bytes);
}

static void
release(void *allocation)
{
    HeapFree(GetProcessHeap(), 0, allocation);
}

static v_error
report_error(v_handle handle, v_routine routine, v_error error)
{
    if (error == V_SUCCESS)
        return V_SUCCESS;
    if (handle)
        ++handle->active_callbacks;
    rr_report_error(handle, routine, error, 0);
    if (handle)
        --handle->active_callbacks;
    return error;
}

v_error __cdecl
V_CreateVerite(v_u32 board, HWND window, v_handle *handle, char *microcode)
{
    unsigned i;
    v_error status;
    if (!handle)
        return report_error(NULL, V_R_CreateVerite, V_PARAM_ERROR);
    *handle = NULL;
    if (board != 0)
        return report_error(NULL, V_R_CreateVerite, V_PARAM_ERROR);
    if (microcode && *microcode)
        return report_error(NULL, V_R_CreateVerite, V_CANNOT_LOAD_UCODE);
    *handle = allocate(sizeof(**handle));
    if (!*handle)
        return report_error(NULL, V_R_CreateVerite, V_ALLOC_FAILED);
    status = rr_board_open(&(*handle)->board);
    if (status != V_SUCCESS) {
        release(*handle);
        *handle = NULL;
        return report_error(NULL, V_R_CreateVerite, status);
    }
    (*handle)->window = window;
    (*handle)->display_type = V_WINDOWED_APP;
    (*handle)->sync_command = RR_FIFO_SYNC;
    ov_color_state_reset(&(*handle)->draw.color);
    for (i = 0; i < 256; ++i)
        (*handle)->display_palette[i] = i * 0x010101u;
    return V_SUCCESS;
}

v_error __cdecl
V_EnumVeriteBoards(HWND window, v_u32 board, v_verite_info *info)
{
    const v_verite_info software = { 0 };

    (void) window;
    if (!info)
        return report_error(NULL, V_R_EnumVeriteBoards, V_PARAM_ERROR);
    *info = software;
    return board || !rr_board_enum(info)
        ? report_error(NULL, V_R_EnumVeriteBoards, V_CANNOT_GET_BOARDINFO) : V_SUCCESS;
}

v_u32 __cdecl
V_GetUseDMA(v_handle handle)
{
    /* The software device submits work without hardware DMA. */
    (void) handle;
    return 0;
}

void __cdecl
V_SetUserPrivate(v_handle handle, v_u32 value)
{
    if (handle)
        handle->user_private = value;
}

v_u32 __cdecl
V_GetUserPrivate(v_handle handle)
{
    return handle ? handle->user_private : 0;
}

static int
place_window(HWND window, LONG style, const RECT *rect)
{
    SetLastError(0);
    if (!SetWindowLongA(window, GWL_STYLE, style) && GetLastError())
        return 0;
    return SetWindowPos(window, NULL, rect->left, rect->top, rect->right - rect->left,
                        rect->bottom - rect->top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE) != 0;
}

static int
place_fullscreen(v_handle handle)
{
    RECT desktop;

    desktop.left = desktop.top = 0;
    desktop.right = GetSystemMetrics(SM_CXSCREEN);
    desktop.bottom = GetSystemMetrics(SM_CYSCREEN);
    return place_window(handle->window, (handle->window_style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP, &desktop);
}

static BOOL
get_display_mode(DWORD index, DEVMODEA *mode)
{
    mode->dmSize = sizeof(*mode);
    mode->dmDriverExtra = 0;
    if (EnumDisplaySettingsA(NULL, index, mode))
        return TRUE;

    /* The original Win95 structure ends before the color-management fields. */
    mode->dmSize = (WORD) FIELD_OFFSET(DEVMODEA, dmICMMethod);
    mode->dmDriverExtra = 0;
    return EnumDisplaySettingsA(NULL, index, mode);
}

static LONG
apply_display_mode(DEVMODEA *mode)
{
    mode->dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFLAGS;
    if (mode->dmDisplayFrequency > 1)
        mode->dmFields |= DM_DISPLAYFREQUENCY;
    return ChangeDisplaySettingsA(mode, CDS_FULLSCREEN);
}

static int
get_current_display_mode(DEVMODEA *mode)
{
    HDC screen;

    if (get_display_mode(ENUM_CURRENT_SETTINGS, mode) && mode->dmPelsWidth && mode->dmPelsHeight
        && mode->dmBitsPerPel)
        return 1;
    screen = GetDC(NULL);
    if (!screen)
        return 0;
    /* Win95 drivers can enumerate their modes without supporting the current-mode index. */
    mode->dmPelsWidth = GetDeviceCaps(screen, HORZRES);
    mode->dmPelsHeight = GetDeviceCaps(screen, VERTRES);
    mode->dmBitsPerPel = GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES);
    mode->dmDisplayFrequency = GetDeviceCaps(screen, VREFRESH);
    mode->dmDisplayFlags = 0;
    ReleaseDC(NULL, screen);
    return mode->dmPelsWidth && mode->dmPelsHeight && mode->dmBitsPerPel;
}

static v_error
restore_display_mode(v_handle handle)
{
    LONG status = DISP_CHANGE_SUCCESSFUL;

    if (InterlockedExchange(&display_mode_busy, 1))
        return V_CMDBUFFER_INUSE;
    if (display_mode_owner == handle) {
        ++handle->active_callbacks;
        status = apply_display_mode(&handle->previous_mode);
        --handle->active_callbacks;
        if (status == DISP_CHANGE_SUCCESSFUL)
            display_mode_owner = NULL;
    }
    InterlockedExchange(&display_mode_busy, 0);
    return status == DISP_CHANGE_SUCCESSFUL ? V_SUCCESS : V_DD_RESTOREDISPLAYMODE;
}

v_error __cdecl
V_SetDisplayType(v_handle handle, v_u32 display_type)
{
    v_error status;

    if (!handle || (display_type != V_WINDOWED_APP && display_type != V_FULLSCREEN_APP))
        return report_error(handle, V_R_SetDisplayType, V_PARAM_ERROR);
    if (handle->display_type == display_type)
        return V_SUCCESS;
    if (handle->active_callbacks)
        return report_error(handle, V_R_SetDisplayType, V_CMDBUFFER_INUSE);
    status = finish_submissions(handle);
    if (status != V_SUCCESS)
        return report_error(handle, V_R_SetDisplayType, status);
    if (handle->window) {
        if (display_type == V_FULLSCREEN_APP) {
            if (!GetWindowRect(handle->window, &handle->window_rect))
                return report_error(handle, V_R_SetDisplayType, V_DD_BLT);
            handle->window_style = GetWindowLongA(handle->window, GWL_STYLE);
            if (!place_fullscreen(handle)) {
                (void) place_window(handle->window, handle->window_style, &handle->window_rect);
                return report_error(handle, V_R_SetDisplayType, V_DD_BLT);
            }
        } else {
            status = restore_display_mode(handle);
            if (status != V_SUCCESS)
                return report_error(handle, V_R_SetDisplayType, status);
            if (!place_window(handle->window, handle->window_style, &handle->window_rect))
                return report_error(handle, V_R_SetDisplayType, V_DD_BLT);
        }
    }
    handle->display_width = handle->display_height = handle->display_linebytes = 0;
    if (display_type == V_WINDOWED_APP)
        stop_stereo(handle);
    handle->display_type = display_type;
    return V_SUCCESS;
}

v_u32 __cdecl
V_GetDisplayType(v_handle handle)
{
    return handle ? handle->display_type : 0;
}

static int
mode_matches(const DEVMODEA *mode, v_u32 width, v_u32 height, v_u32 bpp, v_u32 refresh)
{
    return mode->dmPelsWidth == width && mode->dmPelsHeight == height && mode->dmBitsPerPel == bpp
           && (!refresh || mode->dmDisplayFrequency == refresh);
}

static v_error
set_fullscreen_mode(v_handle handle, v_u32 width, v_u32 height, v_u32 bpp, v_u32 refresh)
{
    DEVMODEA current = { 0 }, requested = { 0 };
    DWORD index;

    if (display_mode_owner && display_mode_owner != handle)
        return V_CMDBUFFER_INUSE;
    if (!get_current_display_mode(&current))
        return V_DD_SETDISPLAYMODE;
    if (mode_matches(&current, width, height, bpp, refresh))
        return V_SUCCESS;
    for (index = 0; get_display_mode(index, &requested); ++index) {
        if (mode_matches(&requested, width, height, bpp, refresh))
            break;
    }
    if (!mode_matches(&requested, width, height, bpp, refresh)
        || apply_display_mode(&requested) != DISP_CHANGE_SUCCESSFUL)
        return V_DD_SETDISPLAYMODE;
    if (place_fullscreen(handle) == 0) {
        if (apply_display_mode(&current) == DISP_CHANGE_SUCCESSFUL)
            return V_DD_SETDISPLAYMODE;
        /* Retain the saved desktop so the caller can retry restoration. */
        if (!display_mode_owner) {
            handle->previous_mode = current;
            display_mode_owner = handle;
        }
        return V_DD_SETDISPLAYMODE;
    }
    if (!display_mode_owner) {
        handle->previous_mode = current;
        display_mode_owner = handle;
    }
    return V_SUCCESS;
}

v_error __cdecl
V_SetDisplayMode(v_handle handle, v_u32 width, v_u32 height, v_u32 bpp, v_u32 refresh_rate)
{
    v_error status;

    if (!handle || !width || !height || !bpp)
        return report_error(handle, V_R_SetDisplayMode, V_PARAM_ERROR);
    if (handle->display_type != V_FULLSCREEN_APP)
        return report_error(handle, V_R_SetDisplayMode, V_FULLSCREEN_MODE_ONLY);
    if (!handle->window || !IsWindow(handle->window))
        return report_error(handle, V_R_SetDisplayMode, V_DD_SETDISPLAYMODE);
    if (handle->active_callbacks)
        return report_error(handle, V_R_SetDisplayMode, V_CMDBUFFER_INUSE);
    status = finish_submissions(handle);
    if (status != V_SUCCESS)
        return report_error(handle, V_R_SetDisplayMode, status);
    if (InterlockedExchange(&display_mode_busy, 1))
        return report_error(handle, V_R_SetDisplayMode, V_CMDBUFFER_INUSE);
    ++handle->active_callbacks;
    status = set_fullscreen_mode(handle, width, height, bpp, refresh_rate);
    --handle->active_callbacks;
    InterlockedExchange(&display_mode_busy, 0);
    if (status != V_SUCCESS)
        return report_error(handle, V_R_SetDisplayMode, status);
    handle->display_width = (unsigned) width;
    handle->display_height = (unsigned) height;
    handle->display_linebytes = 0;
    return V_SUCCESS;
}

static int
scanout_layout(v_buffer_group group, unsigned linebytes, unsigned *width, unsigned *height, unsigned *pitch)
{
    v_handle handle = group->owner;
    unsigned bytes = ov_color_bytes(group->format);
    unsigned plane_pixels_count = group->width * group->height;

    *width = group->width;
    *height = group->height;
    if (handle->display_width && handle->display_width < *width)
        *width = handle->display_width;
    if (handle->display_height && handle->display_height < *height)
        *height = handle->display_height;
    if (!bytes)
        return 0;
    *pitch = linebytes ? linebytes / bytes : group->width;
    return *pitch >= *width && *height - 1 <= (plane_pixels_count - *width) / *pitch;
}

v_error __cdecl
V_SetDisplayLinebytes(v_handle handle, v_u32 linebytes)
{
    v_error status;
    v_buffer_group group;

    if (!handle || linebytes > OV_RASTER_PIXEL_LIMIT * 4 || (linebytes & 3))
        return report_error(handle, V_R_SetDisplayLinebytes, V_PARAM_ERROR);
    if (handle->display_type != V_FULLSCREEN_APP)
        return report_error(handle, V_R_SetDisplayLinebytes, V_FULLSCREEN_MODE_ONLY);
    if (handle->active_callbacks)
        return report_error(handle, V_R_SetDisplayLinebytes, V_CMDBUFFER_INUSE);
    status = finish_submissions(handle);
    if (status != V_SUCCESS)
        return report_error(handle, V_R_SetDisplayLinebytes, status);
    for (group = handle->groups; group; group = group->next) {
        unsigned width, height, pitch;

        if ((group->surface.buffer_mask & V_SURFACE_PRIMARY)
            && !scanout_layout(group, (unsigned) linebytes, &width, &height, &pitch))
            return report_error(handle, V_R_SetDisplayLinebytes, V_PARAM_ERROR);
    }
    handle->display_linebytes = (unsigned) linebytes;
    return V_SUCCESS;
}

v_error __cdecl
V_DestroyVerite(v_handle handle)
{
    v_buffer_group group;
    v_error status;

    if (!handle)
        return report_error(handle, V_R_DestroyVerite, V_PARAM_ERROR);
    if (handle->active_callbacks)
        return report_error(handle, V_R_DestroyVerite, V_CMDBUFFER_INUSE);
    for (group = handle->groups; group; group = group->next) {
        unsigned i;
        for (i = 0; i < group->count; ++i)
            if (group->access[i].borrower)
                return report_error(handle, V_R_DestroyVerite, V_CMDBUFFER_INUSE);
    }
    (void) finish_submissions(handle);
    stop_stereo(handle);
    if (handle->display_type == V_FULLSCREEN_APP && handle->window) {
        status = restore_display_mode(handle);
        if (status != V_SUCCESS)
            return report_error(handle, V_R_DestroyVerite, status);
        (void) place_window(handle->window, handle->window_style, &handle->window_rect);
    }
    while (handle->buffers)
        V_DestroyCmdBuffer(handle->buffers);
    while (handle->groups) {
        v_buffer_group group = handle->groups;

        while (group->views)
            group = group->next;
        V_DestroyBufferGroup(handle, group);
    }
    while (handle->memory)
        V_FreeMemoryObject(handle, handle->memory);
    rr_board_close(handle->board);
    release(handle);
    return V_SUCCESS;
}

static v_memory
create_memory(v_handle handle, v_u32 *address, v_u32 size_bytes, int owned)
{
    v_memory memory;
    SIZE_T extra = owned ? size_bytes : 0;

    if (!handle || !size_bytes || extra > INT_MAX - sizeof(*memory)
        || (!owned && (!address || size_bytes - 1 > ULONG_MAX - (ULONG_PTR) address)))
        return NULL;
    memory = allocate(sizeof(*memory) + extra);
    if (!memory)
        return NULL;
    memory->owner = handle;
    memory->size = (unsigned) size_bytes;
    memory->data = owned ? (v_u32 *) (memory + 1) : address;
    memory->owned = owned;
    memory->locked = owned;
    memory->next = handle->memory;
    handle->memory = memory;
    return memory;
}

v_memory __cdecl
V_AllocLockedMem(v_handle handle, v_u32 size_bytes)
{
    return create_memory(handle, NULL, size_bytes, 1);
}

v_memory __cdecl
V_AllocMemoryObject(v_handle handle, v_u32 *address, v_u32 size_bytes)
{
    return create_memory(handle, address, size_bytes, 0);
}

v_error __cdecl
V_SetMemoryObject(v_memory memory, v_u32 *address, v_u32 size_bytes)
{
    if (!memory)
        return V_PARAM_ERROR;
    if (!address)
        return V_SUCCESS;
    if (memory->owned || !size_bytes || size_bytes - 1 > ULONG_MAX - (ULONG_PTR) address)
        return V_PARAM_ERROR;
    if (memory->owner->active_callbacks)
        return V_CMDBUFFER_INUSE;
    memory->data = address;
    memory->size = (unsigned) size_bytes;
    memory->locked = 0;
    return V_SUCCESS;
}

v_u32 *__cdecl
V_GetMemoryObjectAddress(v_memory memory)
{
    return memory ? memory->data : NULL;
}

v_u32 __cdecl
V_GetMemoryObjectSize(v_memory memory)
{
    return memory ? memory->size : 0;
}

v_u32 __cdecl
V_GetMemoryObjectStatus(v_memory memory)
{
    return memory && memory->locked ? V_PAGES_LOCKED : V_PAGES_UNLOCKED;
}

v_error __cdecl
V_LockPages(v_handle handle, v_memory memory)
{
    if (!handle || !memory || memory->owner != handle)
        return report_error(handle, V_R_LockPages, V_PARAM_ERROR);
    memory->locked = 1;
    return V_SUCCESS;
}

v_error __cdecl
V_UnlockPages(v_handle handle, v_memory memory)
{
    if (!handle || !memory || memory->owner != handle)
        return report_error(handle, V_R_UnlockPages, V_PARAM_ERROR);
    memory->locked = 0;
    return V_SUCCESS;
}

v_error __cdecl
V_FreeLockedMem(v_handle handle, v_memory memory)
{
    v_memory *link;

    if (!handle || !memory || memory->owner != handle)
        return report_error(handle, V_R_FreeLockedMem, V_PARAM_ERROR);
    if (handle->active_callbacks)
        return report_error(handle, V_R_FreeLockedMem, V_CMDBUFFER_INUSE);
    for (link = &handle->memory; *link != memory; link = &(*link)->next)
        continue;
    *link = memory->next;
    release(memory);
    return V_SUCCESS;
}

void __cdecl
V_FreeMemoryObject(v_handle handle, v_memory memory)
{
    (void) V_FreeLockedMem(handle, memory);
}

v_cmdbuffer __cdecl
V_CreateCmdBuffer(v_handle handle, int dma_entries, int command_bytes)
{
    v_cmdbuffer buffer;
    unsigned capacity;
    unsigned limit = INT_MAX / sizeof(struct rr_command);

    if (!handle || dma_entries < 0 || command_bytes < 0)
        return NULL;
    capacity = command_bytes ? (unsigned) command_bytes / sizeof(v_u32) : 128;
    if (!capacity || capacity > limit || (unsigned) dma_entries > limit - capacity)
        return NULL;
    buffer = allocate(sizeof(*buffer));
    if (!buffer)
        return NULL;
    buffer->commands = allocate((capacity + (unsigned) dma_entries) * sizeof(*buffer->commands));
    if (!buffer->commands) {
        release(buffer);
        return NULL;
    }
    buffer->command_words = allocate(capacity * sizeof(*buffer->command_words));
    if (!buffer->command_words) {
        release(buffer->commands);
        release(buffer);
        return NULL;
    }

    buffer->owner = handle;
    buffer->capacity = capacity;
    buffer->dma_capacity = (unsigned) dma_entries;
    buffer->completion = V_SUCCESS;
    buffer->next = handle->buffers;
    handle->buffers = buffer;
    return buffer;
}

v_error __cdecl
V_DestroyCmdBuffer(v_cmdbuffer buffer)
{
    v_cmdbuffer *link;

    if (!buffer)
        return report_error(buffer ? buffer->owner : NULL, V_R_DestroyCmdBuffer, V_PARAM_ERROR);
    if (buffer->pending || buffer->in_callback)
        return report_error(buffer ? buffer->owner : NULL, V_R_DestroyCmdBuffer, V_CMDBUFFER_INUSE);
    for (link = &buffer->owner->buffers; *link != buffer; link = &(*link)->next)
        continue;
    *link = buffer->next;
    V_ResetCmdBuffer(buffer);
    release(buffer->command_words);
    release(buffer->commands);
    release(buffer);
    return V_SUCCESS;
}

void __cdecl
V_ResetCmdBuffer(v_cmdbuffer buffer)
{
    unsigned i;

    if (!buffer || buffer->pending)
        return;
    for (i = 0; i < buffer->count; ++i) {
        if (buffer->commands[i].kind == RR_UPLOAD)
            release((void *) buffer->commands[i].value.upload.data);
        else if (buffer->commands[i].kind == RR_FIFO_SEGMENT && buffer->commands[i].value.fifo.owned)
            release(buffer->commands[i].value.fifo.words);
        else if (buffer->commands[i].kind == RR_DRAW_HOST)
            release((void *) buffer->commands[i].value.host.data);
    }
    buffer->count = 0;
    buffer->used = 0;
    buffer->raw_used = 0;
    buffer->dma_used = 0;
    buffer->completion = V_SUCCESS;
    collect_released_views(buffer->owner);
}

void __cdecl
V_SetCmdBufferCallBack(v_cmdbuffer buffer, v_cmdbuffer_callback callback)
{
    if (buffer && !buffer->pending)
        buffer->callback = callback;
}

v_cmdbuffer_callback __cdecl
V_GetCmdBufferCallBack(v_cmdbuffer buffer)
{
    return buffer ? buffer->callback : NULL;
}

v_handle __cdecl
V_GetCmdBufferHandle(v_cmdbuffer buffer)
{
    return buffer ? buffer->owner : NULL;
}

v_error __cdecl
V_GetCmdBufferFreeSpace(v_cmdbuffer buffer, v_u32 *entries, v_u32 *dma_entries)
{
    if (!buffer || !entries || !dma_entries)
        return V_PARAM_ERROR;
    *entries = buffer->pending ? 0 : buffer->capacity - buffer->used;
    *dma_entries = buffer->pending ? 0 : buffer->dma_capacity - buffer->dma_used;
    return V_SUCCESS;
}

/* Root allocations are linked in address order. Views do not own VRAM. */
static v_u32
video_memory_gap(v_handle handle, v_u32 requested, v_foreignAddress *base, v_u32 *free_bytes)
{
    v_buffer_group group;
    v_foreignAddress cursor = RR_VRAM_FIRST;
    v_u32 largest = 0, available = 0;

    *base = 0;
    for (group = handle->groups; ; group = group->next) {
        v_foreignAddress next;
        v_u32 gap;

        if (group && (group->backing || !group->board_base))
            continue;
        next = group ? group->board_base : rr_board_vram_end(handle->board);
        gap = next - cursor;
        if (gap > largest)
            largest = gap;
        if (requested && !*base && gap >= requested)
            *base = cursor;
        available += gap;
        if (!group)
            break;
        cursor = (next + surface_row_bytes(group->format, group->width) * group->height * group->count
                  + 15u) & ~15UL;
    }
    if (free_bytes)
        *free_bytes = available;
    return largest;
}

static v_error
create_group(v_handle handle, v_buffer_group *group, v_u32 *memory_bytes,
             v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height,
             v_buffer_group backing, unsigned first_plane, unsigned offset)
{
    v_buffer_group created;
    v_u32 size;
    unsigned i;
    unsigned colors = (mask & V_SURFACE_PRIMARY) ? 2 : 1;
    unsigned row_bytes;
    v_u32 native_size;
    v_foreignAddress base = 0;
    int measure_only = !backing && offset == UINT_MAX;

    if (!group)
        return V_PARAM_ERROR;
    *group = NULL;
    if (memory_bytes)
        *memory_bytes = 0;
    if (!handle || (mask & ~(V_SURFACE_PRIMARY | V_SURFACE_Z_BUFFER))
        || count == 0 || count > colors + ((mask & V_SURFACE_Z_BUFFER) != 0)
        || width == 0 || width > OV_RASTER_PIXEL_LIMIT
        || height == 0 || height > OV_RASTER_PIXEL_LIMIT)
        return V_PARAM_ERROR;
    row_bytes = surface_row_bytes((unsigned) format, (unsigned) width);
    if (!row_bytes || (indexed_texture((unsigned) format) && (mask || count != 1))
        || (ov_color_bytes((unsigned) format) != 2 && (mask & V_SURFACE_Z_BUFFER))
        || ((format == V_PIXFMT_8A || format == V_PIXFMT_332) && (mask & V_SURFACE_PRIMARY)))
        return V_BAD_PIXFMT;
    if (handle->board && !measure_only && ov_color_bytes((unsigned) format) != 2)
        return V_BAD_PIXFMT;

    size = width * height * count;
    native_size = row_bytes * height * count;
    if (!backing && !measure_only) {
        video_memory_gap(handle, native_size, &base, NULL);
        if (!base)
            return V_ALLOC_FAILED;
    }
    created = allocate(sizeof(*created));
    if (!created)
        return V_ALLOC_FAILED;
    if (backing) {
        unsigned backing_pixels = backing->width * backing->height;
        unsigned pixel_bytes = ov_color_bytes(backing->format);

        created->pixels = backing->pixels + first_plane * backing_pixels;
        if (offset)
            created->pixels += offset / pixel_bytes;
        created->board_base = backing->board_base + first_plane * backing->height
            * surface_row_bytes(backing->format, backing->width) + offset;
        created->backing = backing;
        created->first_plane = first_plane;
        ++backing->views;
    } else if (!measure_only) {
        created->pixels = allocate(size * sizeof(*created->pixels));
        if (!created->pixels) {
            release(created);
            return V_ALLOC_FAILED;
        }
        created->board_base = base;
        if (handle->board && !rr_board_write(handle->board, base, created->pixels, (native_size + 1u) & ~1u)) {
            release(created->pixels);
            release(created);
            return V_ALLOC_FAILED;
        }
    }
    created->width = (unsigned) width;
    created->height = (unsigned) height;
    created->count = (unsigned) count;
    created->format = (unsigned) format;
    created->has_depth = (mask & V_SURFACE_Z_BUFFER) != 0;
    for (i = 0; i < count; ++i)
        created->slots[i] = i;
    created->surface.width = width;
    created->surface.height = height;
    created->surface.pixel_fmt = format;
    created->surface.memsize = native_size;
    created->surface.num_buffers = count;
    created->surface.buffer_mask = mask;
    created->surface.color_pad = 1;
    if (indexed_texture((unsigned) format))
        created->surface.palette = created->texture_palette;
    created->surface.buffer_group = created;

    created->owner = handle;
    {
        v_buffer_group *position = &handle->groups;
        while (*position && (*position)->board_base < created->board_base)
            position = &(*position)->next;
        created->next = *position;
        *position = created;
    }
    *group = created;
    if (memory_bytes)
        *memory_bytes = created->surface.memsize;
    return V_SUCCESS;
}

v_error __cdecl
V_CreateBufferGroup(v_handle handle, v_buffer_group *group, v_u32 *memory_bytes,
                    v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height)
{
    return report_error(handle, V_R_CreateBufferGroup,
                        create_group(handle, group, memory_bytes, mask, count, format, width, height, NULL, 0, 0));
}

v_error __cdecl
V_PointBufferGroup(v_handle handle, v_buffer_group *group, v_u32 *memory_bytes,
                   v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height,
                   v_foreignAddress address)
{
    unsigned index, offset, first;
    v_buffer_group source;

    if (!group)
        return report_error(handle, V_R_PointBufferGroup, V_PARAM_ERROR);
    *group = NULL;
    if (memory_bytes)
        *memory_bytes = 0;
    /* A zero address requests a layout descriptor without a VRAM binding. */
    if (!address)
        return report_error(handle, V_R_PointBufferGroup,
                            create_group(handle, group, memory_bytes, mask, count, format, width, height,
                                         NULL, 0, UINT_MAX));
    source = openrredline_resolve_address(handle, address, &index, &offset);
    if (!source || !width || width > OV_RASTER_PIXEL_LIMIT || !height || height > OV_RASTER_PIXEL_LIMIT)
        return report_error(handle, V_R_PointBufferGroup, V_PARAM_ERROR);
    first = source->slots[index];
    if (offset || format != source->format || width != source->width || height != source->height) {
        unsigned bytes = ov_color_bytes(source->format);
        unsigned plane_bytes = (unsigned) V_GetBufferLinebytes(source, index) * source->height;

        if (mask || count != 1 || !is_color_plane(source, index) || !bytes
            || ov_color_bytes((unsigned) format) != bytes || offset % bytes
            || width * height * bytes > plane_bytes - offset)
            return report_error(handle, V_R_PointBufferGroup, V_PARAM_ERROR);
        return report_error(handle, V_R_PointBufferGroup,
                            create_group(handle, group, memory_bytes, mask, count, format, width, height,
                                         source, first, offset));
    }
    if (!count || count > source->count - first)
        return report_error(handle, V_R_PointBufferGroup, V_INVALID_BUFFER);
    if (((first + count == source->count) && source->has_depth) != ((mask & V_SURFACE_Z_BUFFER) != 0))
        return report_error(handle, V_R_PointBufferGroup, V_PARAM_ERROR);
    return report_error(handle, V_R_PointBufferGroup,
                        create_group(handle, group, memory_bytes, mask, count, format, width, height, source, first, 0));
}

struct rr_display_mode {
    v_u32 width, height, depth, refresh;
};

typedef v_u32 (__cdecl *rr_display_mode_callback)(struct rr_display_mode *, void *);

static v_error __cdecl
available_video_memory(v_handle handle, v_u32 *total, v_u32 *free_bytes)
{
    v_foreignAddress unused;

    if (!handle || !total || !free_bytes)
        return V_PARAM_ERROR;
    *total = rr_board_vram_end(handle->board);
    video_memory_gap(handle, 0, &unused, free_bytes);
    return V_SUCCESS;
}

static v_error __cdecl
largest_video_buffer(v_handle handle, v_buffer_group *group, v_u32 *bytes, v_u32 width)
{
    v_foreignAddress unused;
    v_u32 rows;

    if (!handle || !group || !bytes || !width || width > OV_RASTER_PIXEL_LIMIT)
        return V_PARAM_ERROR;
    *group = NULL;
    *bytes = 0;
    rows = video_memory_gap(handle, 0, &unused, NULL) / (width * 2u);
    if (!rows)
        return V_ALLOC_FAILED;
    if (rows > OV_RASTER_PIXEL_LIMIT)
        rows = OV_RASTER_PIXEL_LIMIT;
    return create_group(handle, group, bytes, 0, 1, V_PIXFMT_565, width, rows, NULL, 0, 0);
}

static v_error __cdecl
enum_display_modes(v_handle handle, rr_display_mode_callback callback,
                   const struct rr_display_mode *filter, void *data)
{
    DWORD index;
    DEVMODEA display = { 0 };

    if (!handle || !callback)
        return V_PARAM_ERROR;
    display.dmSize = (WORD) FIELD_OFFSET(DEVMODEA, dmICMMethod);
    for (index = 0; EnumDisplaySettingsA(NULL, index, &display); ++index) {
        struct rr_display_mode mode;

        mode.width = display.dmPelsWidth;
        mode.height = display.dmPelsHeight;
        mode.depth = display.dmBitsPerPel;
        mode.refresh = display.dmDisplayFrequency;
        if (filter && ((filter->width && filter->width != mode.width)
            || (filter->height && filter->height != mode.height)
            || (filter->depth && filter->depth != mode.depth)
            || (filter->refresh && filter->refresh != mode.refresh)))
            continue;
        if (callback(&mode, data))
            break;
    }
    return V_SUCCESS;
}

void *__cdecl
openrredline_display_extension(const char *name)
{
    if (lstrcmpA(name, "V_GetAvailableVidMem") == 0)
        return (void *) available_video_memory;
    if (lstrcmpA(name, "V_GetLargestBuffer") == 0)
        return (void *) largest_video_buffer;
    if (lstrcmpA(name, "V_EnumDisplayModes") == 0)
        return (void *) enum_display_modes;
    return NULL;
}

v_surface *__cdecl
openrredline_surface(v_buffer_group group)
{
    return &group->surface;
}

static int
group_in_flight(v_handle handle, v_buffer_group group)
{
    v_cmdbuffer buffer;
    int bound = handle->draw.destination == group || handle->draw.texture == group || handle->draw.depth == group;

    if (handle->pending_head && bound)
        return 1;
    for (buffer = handle->buffers; buffer; buffer = buffer->next) {
        unsigned i;
        if (group->backing && bound && buffer->count)
            return 1;
        for (i = 0; i < buffer->count; ++i) {
            if (buffer->commands[i].group == group)
                return 1;
            if (buffer->commands[i].kind == RR_STEREO_BASE && buffer->commands[i].value.stereo.odd_group == group)
                return 1;
        }
    }
    return 0;
}

static void
destroy_group(v_handle handle, v_buffer_group group)
{
    v_buffer_group *link;

    for (link = &handle->groups; *link != group; link = &(*link)->next)
        continue;
    *link = group->next;
    if (handle->draw.destination == group)
        handle->draw.destination = NULL;
    if (handle->draw.texture == group)
        handle->draw.texture = NULL;
    if (handle->draw.depth == group)
        handle->draw.depth = NULL;
    if (handle->displayed_group == group)
        handle->displayed_group = NULL;
    if (handle->stereo_group[0] == group || handle->stereo_group[1] == group)
        stop_stereo(handle);
    if (group->backing)
        --group->backing->views;
    else if (group->pixels)
        release(group->pixels);
    if (group->released)
        --handle->released_views;
    release(group);
}

static void
collect_released_views(v_handle handle)
{
    v_buffer_group group, next;

    if (handle->active_callbacks || !handle->released_views)
        return;
    for (group = handle->groups; group; group = next) {
        next = group->next;
        if (group->released && !group_in_flight(handle, group))
            destroy_group(handle, group);
    }
}

v_error __cdecl
V_DestroyBufferGroup(v_handle handle, v_buffer_group group)
{
    v_buffer_group backing;
    unsigned i;

    if (!handle || !group || group->owner != handle)
        return report_error(handle, V_R_DestroyBufferGroup, V_PARAM_ERROR);
    if (group->views)
        return report_error(handle, V_R_DestroyBufferGroup, V_CMDBUFFER_INUSE);
    backing = group->backing ? group->backing : group;
    for (i = 0; i < backing->count; ++i)
        if (backing->access[i].borrower == group)
            return report_error(handle, V_R_DestroyBufferGroup, V_CMDBUFFER_INUSE);
    if (handle->active_callbacks || group_in_flight(handle, group)) {
        if (!group->backing)
            return report_error(handle, V_R_DestroyBufferGroup, V_CMDBUFFER_INUSE);
        if (!group->released) {
            group->released = 1;
            ++handle->released_views;
        }
    } else {
        destroy_group(handle, group);
    }
    return V_SUCCESS;
}

v_u32 __cdecl
V_GetBufferLinebytes(v_buffer_group group, v_u32 index)
{
    return group && index < group->count ? surface_row_bytes(group->format, group->width) : 0;
}

#define RR_LINEAR_STRIDE 0x80000000UL

static unsigned
decoded_stride(unsigned code)
{
    static const unsigned low[8] = { 0, 256, 512, 1024, 4, 768, 576, 1152 };
    static const unsigned high[8] = { 0, 16, 32, 64, 128, 1024, 2048, 4096 };
    return low[code & 7] + high[(code >> 4) & 7];
}

v_u32 __cdecl
V_Linebytes(v_handle handle, v_u32 stride)
{
    if (!handle)
        return 0;
    if (stride & RR_LINEAR_STRIDE)
        return stride & ~RR_LINEAR_STRIDE;
    return stride & ~0x77UL ? 0 : decoded_stride((unsigned) stride);
}

v_u32 __cdecl
V_Stride(v_handle handle, v_u32 linebytes)
{
    unsigned code;

    if (!handle || !linebytes || linebytes >= RR_LINEAR_STRIDE)
        return 0;
    for (code = 0; code <= 0x77; ++code)
        if (!(code & 8) && decoded_stride(code) == linebytes)
            return code;
    return RR_LINEAR_STRIDE | linebytes;
}

v_u32 __cdecl
V_GetBufferStride(v_buffer_group group, v_u32 index)
{
    return group && index < group->count ? V_Stride(group->owner, V_GetBufferLinebytes(group, index)) : 0;
}

v_foreignAddress __cdecl
V_GetBufferAddress(v_buffer_group group, v_u32 index)
{
    return group && group->board_base && index < group->count
           ? group->board_base + group->slots[index] * group->height * V_GetBufferLinebytes(group, index)
           : 0;
}

v_buffer_group __cdecl
openrredline_resolve_address(v_handle handle, v_foreignAddress address, unsigned *index, unsigned *offset)
{
    v_buffer_group group;

    for (group = handle ? handle->groups : NULL; group; group = group->next) {
        unsigned i, plane_bytes;
        if (group->backing || !group->board_base)
            continue;
        plane_bytes = group->height * V_GetBufferLinebytes(group, 0);
        for (i = 0; i < group->count; ++i) {
            v_foreignAddress base = V_GetBufferAddress(group, i);
            if (address >= base && address - base < plane_bytes) {
                if (index)
                    *index = i;
                if (offset)
                    *offset = (unsigned) (address - base);
                return group;
            }
        }
    }
    return NULL;
}

v_buffer_group __cdecl
openrredline_resolve_texture(v_handle handle, v_foreignAddress address, unsigned *index)
{
    v_buffer_group group, allocation;
    unsigned offset;

    if (!address)
        return NULL;
    allocation = openrredline_resolve_address(handle, address, index, &offset);
    if (allocation && !offset)
        return allocation;
    for (group = handle ? handle->groups : NULL; group; group = group->next) {
        unsigned i;

        if (!group->backing || group->released)
            continue;
        for (i = 0; i < group->count; ++i) {
            if (V_GetBufferAddress(group, i) == address) {
                *index = i;
                return group;
            }
        }
    }
    return NULL;
}

static unsigned short *
plane_pixels(v_buffer_group group, unsigned index)
{
    return group->pixels + group->slots[index] * group->width * group->height;
}

static int
transfer_plane(v_buffer_group group, unsigned index, int write)
{
    struct rr_board *board = group->owner->board;
    v_foreignAddress address;
    unsigned bytes;
    unsigned short *pixels;

    if (!board)
        return 1;
    if (!group->pixels || ov_color_bytes(group->format) != 2)
        return 0;
    address = V_GetBufferAddress(group, index);
    bytes = V_GetBufferLinebytes(group, index) * group->height;
    pixels = plane_pixels(group, index);
    return write ? rr_board_write(board, address, pixels, bytes) : rr_board_read(board, address, pixels, bytes);
}

static int
planes_overlap(v_buffer_group first, unsigned first_index, v_buffer_group second, unsigned second_index)
{
    v_foreignAddress a = V_GetBufferAddress(first, first_index);
    v_foreignAddress b = V_GetBufferAddress(second, second_index);
    v_u32 a_bytes = V_GetBufferLinebytes(first, first_index) * first->height;
    v_u32 b_bytes = V_GetBufferLinebytes(second, second_index) * second->height;

    return a < b + b_bytes && b < a + a_bytes;
}

static struct rr_plane_access *
plane_access(v_buffer_group group, unsigned index)
{
    v_buffer_group backing = group->backing ? group->backing : group;
    return &backing->access[group->first_plane + group->slots[index]];
}

static int
group_borrowed(v_buffer_group group)
{
    unsigned i;

    for (i = 0; group && i < group->count; ++i)
        if (plane_access(group, i)->borrower)
            return 1;
    return 0;
}

v_error __cdecl
V_GetBoardAddress(v_handle handle, v_u32 *address, v_foreignAddress *board_address)
{
    ULONG_PTR pointer = (ULONG_PTR) address;
    v_buffer_group group;

    if (!handle || !address || !board_address)
        return V_PARAM_ERROR;
    *board_address = 0;
    for (group = handle->groups; group; group = group->next) {
        unsigned i, pixel_bytes, plane_bytes;
        if (group->backing)
            continue;
        pixel_bytes = ov_color_bytes(group->format);
        plane_bytes = group->height * V_GetBufferLinebytes(group, 0);
        for (i = 0; i < group->count; ++i) {
            ULONG_PTR base = pixel_bytes == 2 ? (ULONG_PTR) plane_pixels(group, i)
                                              : (ULONG_PTR) plane_access(group, i)->host_pixels;
            if (base && pointer >= base && pointer - base < plane_bytes) {
                if (plane_access(group, i)->dc && pixel_bytes != 2)
                    continue;
                *board_address = V_GetBufferAddress(group, i) + pointer - base;
                return V_SUCCESS;
            }
        }
    }
    return V_PARAM_ERROR;
}

v_u32 __cdecl
V_GetBufferMask(v_buffer_group group)
{
    return group ? group->surface.buffer_mask : 0;
}

v_u32 __cdecl
V_GetNumBuffers(v_buffer_group group)
{
    return group ? group->count : 0;
}

static int
primary_back_buffer(v_buffer_group group)
{
    return group && (group->surface.buffer_mask & V_SURFACE_PRIMARY)
           && group->count - group->has_depth >= 2;
}

static void
swap_planes(v_buffer_group group, unsigned first, unsigned second)
{
    unsigned previous = group->slots[first];
    group->slots[first] = group->slots[second];
    group->slots[second] = previous;
}

v_error __cdecl
V_SwapBuffers(v_buffer_group group, v_u32 first, v_u32 second)
{
    v_error status;
    unsigned colors;

    if (!group)
        return report_error(group ? group->owner : NULL, V_R_SwapBuffers, V_PARAM_ERROR);
    colors = group->count - group->has_depth;
    if (first >= colors || second >= colors)
        return report_error(group ? group->owner : NULL, V_R_SwapBuffers, V_INVALID_BUFFER);
    if (plane_access(group, (unsigned) first)->borrower || plane_access(group, (unsigned) second)->borrower)
        return report_error(group ? group->owner : NULL, V_R_SwapBuffers, V_CMDBUFFER_INUSE);
    status = finish_submissions(group->owner);
    if (status != V_SUCCESS)
        return report_error(group ? group->owner : NULL, V_R_SwapBuffers, status);
    swap_planes(group, (unsigned) first, (unsigned) second);
    return V_SUCCESS;
}

static int
has_color(v_buffer_group group)
{
    return group && group->pixels && group->count > group->has_depth;
}

static int
is_color_plane(v_buffer_group group, v_u32 index)
{
    return has_color(group) && index < group->count - group->has_depth;
}

void *__cdecl
V_LockBuffer(v_handle handle, v_buffer_group group, v_u32 index)
{
    struct rr_plane_access *access;
    unsigned short *pixels;
    unsigned row, pitch;

    if (!handle || !group || !group->pixels || group->owner != handle || index >= group->count)
        return NULL;
    access = plane_access(group, (unsigned) index);
    if (access->borrower || finish_submissions(handle) != V_SUCCESS || !transfer_plane(group, (unsigned) index, 0))
        return NULL;
    pixels = plane_pixels(group, (unsigned) index);
    if (ov_color_bytes(group->format) != 2) {
        pitch = surface_row_bytes(group->format, group->width);
        access->host_pixels = allocate(pitch * group->height);
        if (!access->host_pixels)
            return NULL;
        for (row = 0; row < group->height; ++row) {
            unsigned char *target = (unsigned char *) access->host_pixels + row * pitch;
            if (indexed_texture(group->format))
                ov_pack_nibbles(target, pixels + row * group->width, group->width);
            else
                ov_write_pixel_row(target, pixels + row * group->width, group->width, 1);
        }
    } else {
        access->host_pixels = pixels;
    }
    access->borrower = group;
    return access->host_pixels;
}

v_error __cdecl
V_UnlockBuffer(v_handle handle, v_buffer_group group, v_u32 index)
{
    struct rr_plane_access *access;

    if (!handle || !group || group->owner != handle)
        return report_error(handle, V_R_UnlockBuffer, V_PARAM_ERROR);
    if (index >= group->count)
        return report_error(handle, V_R_UnlockBuffer, V_INVALID_BUFFER);
    access = plane_access(group, (unsigned) index);
    if (access->borrower != group || access->dc)
        return report_error(handle, V_R_UnlockBuffer, V_DD_UNLOCK);
    if (ov_color_bytes(group->format) != 2) {
        unsigned short *pixels = plane_pixels(group, (unsigned) index);
        if (indexed_texture(group->format)) {
            unsigned row, pitch = surface_row_bytes(group->format, group->width);
            for (row = 0; row < group->height; ++row)
                ov_unpack_nibbles(pixels + row * group->width,
                                  (unsigned char *) access->host_pixels + row * pitch, group->width);
        } else {
            ov_copy_texture(pixels, group->width, access->host_pixels, group->width,
                            group->width, group->height, 1);
        }
        release(access->host_pixels);
    }
    access->borrower = NULL;
    access->host_pixels = NULL;
    return transfer_plane(group, (unsigned) index, 1) ? V_SUCCESS
        : report_error(handle, V_R_UnlockBuffer, V_DD_UNLOCK);
}

v_error __cdecl
V_GetBufferDC(v_buffer_group group, v_u32 index, HDC *dc)
{
    BITMAPINFO info = { 0 };
    struct rr_plane_access *access;
    const unsigned short *source;
    unsigned *pixels, i;
    v_error status;

    if (!dc)
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, V_PARAM_ERROR);
    *dc = NULL;
    if (!is_color_plane(group, index))
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, V_INVALID_BUFFER);
    if (group->format == V_PIXFMT_8A || indexed_texture(group->format))
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, V_BAD_PIXFMT);
    access = plane_access(group, (unsigned) index);
    if (access->borrower)
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, V_CMDBUFFER_INUSE);
    status = finish_submissions(group->owner);
    if (status != V_SUCCESS)
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, status);
    if (!transfer_plane(group, (unsigned) index, 0))
        return report_error(group->owner, V_R_GetBufferDC, V_DD_GETDC);

    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = (LONG) group->width;
    info.bmiHeader.biHeight = -(LONG) group->height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    access->dc = CreateCompatibleDC(NULL);
    if (!access->dc)
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, V_DD_GETDC);
    access->image = CreateDIBSection(access->dc, &info, DIB_RGB_COLORS, &access->host_pixels, NULL, 0);
    if (access->image)
        access->previous_image = SelectObject(access->dc, access->image);
    if (!access->image || !access->previous_image || access->previous_image == HGDI_ERROR) {
        if (access->image)
            DeleteObject(access->image);
        DeleteDC(access->dc);
        access->image = NULL;
        access->dc = NULL;
        access->previous_image = NULL;
        access->host_pixels = NULL;
        return report_error(group ? group->owner : NULL, V_R_GetBufferDC, V_DD_GETDC);
    }
    source = plane_pixels(group, (unsigned) index);
    pixels = access->host_pixels;
    for (i = 0; i < group->width * group->height; ++i)
        pixels[i] = ov_unpack_color(source[i], group->format);
    access->borrower = group;
    *dc = access->dc;
    return V_SUCCESS;
}

static unsigned short
gdi_color(v_u32 rgb, unsigned format, unsigned short previous)
{
    unsigned r = (rgb >> 16) & 255;
    unsigned g = (rgb >> 8) & 255;
    unsigned b = rgb & 255;

    if (format == V_PIXFMT_332)
        return (unsigned short) ((r & 0xe0) | ((g >> 3) & 0x1c) | (b >> 6));
    if (format == V_PIXFMT_8I)
        return (unsigned short) r;
    if (format == V_PIXFMT_4444)
        return (previous & 0xf000) | ((r & 0xf0) << 4) | (g & 0xf0) | (b >> 4);
    if (format == V_PIXFMT_1555)
        return (previous & 0x8000) | ((r & 0xf8) << 7) | ((g & 0xf8) << 2) | (b >> 3);
    return (unsigned short) (((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}

v_error __cdecl
V_ReleaseBufferDC(v_buffer_group group, v_u32 index, HDC dc)
{
    struct rr_plane_access *access;
    const unsigned *source;
    unsigned short *pixels;
    unsigned i;

    if (!is_color_plane(group, index))
        return report_error(group ? group->owner : NULL, V_R_ReleaseBufferDC, V_INVALID_BUFFER);
    access = plane_access(group, (unsigned) index);
    if (!dc || access->borrower != group || access->dc != dc)
        return report_error(group ? group->owner : NULL, V_R_ReleaseBufferDC, V_DD_RELEASEDC);
    GdiFlush();
    source = access->host_pixels;
    pixels = plane_pixels(group, (unsigned) index);
    for (i = 0; i < group->width * group->height; ++i)
        pixels[i] = gdi_color(source[i], group->format, pixels[i]);
    SelectObject(dc, access->previous_image);
    DeleteObject(access->image);
    DeleteDC(dc);
    access->borrower = NULL;
    access->host_pixels = NULL;
    access->previous_image = NULL;
    access->image = NULL;
    access->dc = NULL;
    return transfer_plane(group, (unsigned) index, 1) ? V_SUCCESS
        : report_error(group->owner, V_R_ReleaseBufferDC, V_DD_RELEASEDC);
}

static v_error
present_window(v_buffer_group group, unsigned index)
{
    v_handle handle = group->owner;
    BITMAPINFO info = { 0 };
    const unsigned short *source;
    unsigned *pixels;
    unsigned width, height, pitch, x, y;
    RECT client;
    HDC dc;
    int rows;

    if (!scanout_layout(group, handle->display_linebytes, &width, &height, &pitch))
        return V_DD_BLT;
    if (!handle->window) {
        handle->displayed_group = group;
        handle->displayed_index = index;
        return V_SUCCESS;
    }
    if (!GetClientRect(handle->window, &client))
        return V_DD_BLT;
    if (client.right <= client.left || client.bottom <= client.top)
        return V_SUCCESS;
    if (!transfer_plane(group, index, 0))
        return V_DD_BLT;
    pixels = allocate(width * height * sizeof(*pixels));
    if (!pixels)
        return V_ALLOC_FAILED;
    source = plane_pixels(group, index);
    for (y = 0; y < height; ++y)
        for (x = 0; x < width; ++x) {
            unsigned native = source[y * pitch + x];
            pixels[y * width + x] = group->format == V_PIXFMT_8I
                                    ? handle->display_palette[native & 255u]
                                    : ov_unpack_color(native, group->format);
        }
    dc = GetDC(handle->window);
    if (!dc) {
        release(pixels);
        return V_DD_BLT;
    }

    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = (LONG) width;
    info.bmiHeader.biHeight = -(LONG) height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, COLORONCOLOR);
    rows = StretchDIBits(dc, client.left, client.top, client.right - client.left,
                         client.bottom - client.top, 0, 0, (int) width, (int) height,
                         pixels, &info, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(handle->window, dc);
    release(pixels);
    if ((unsigned) rows == GDI_ERROR)
        return V_DD_BLT;
    handle->displayed_group = group;
    handle->displayed_index = index;
    return V_SUCCESS;
}

static const char stereo_owner_property[] = "OpenRRedline.StereoOwner";

static void
stop_stereo(v_handle handle)
{
    HWND window = handle->window;

    if (window && GetPropA(window, stereo_owner_property) == (HANDLE) handle) {
        KillTimer(window, (UINT_PTR) handle);
        RemovePropA(window, stereo_owner_property);
    }
    handle->stereo_group[0] = handle->stereo_group[1] = NULL;
}

static void CALLBACK
stereo_tick(HWND window, UINT message, UINT_PTR token, DWORD timestamp)
{
    v_handle handle = (v_handle) GetPropA(window, stereo_owner_property);
    v_buffer_group group;
    unsigned field;

    (void) message;
    (void) timestamp;
    if (!handle || token != (UINT_PTR) handle || handle->active_callbacks)
        return;
    field = handle->stereo_frame;
    group = handle->stereo_group[field];
    if (!group || group_borrowed(group))
        return;
    ++handle->active_callbacks;
    if (present_window(group, handle->stereo_index[field]) == V_SUCCESS)
        handle->stereo_frame ^= 1;
    --handle->active_callbacks;
}

static v_error
begin_stereo(v_handle handle, const struct rr_command *command)
{
    HWND window = handle->window;
    v_error status;

    if (window) {
        HANDLE existing = GetPropA(window, stereo_owner_property);
        unsigned delay = 16;
        HDC dc = GetDC(window);

        if (dc) {
            int hz = GetDeviceCaps(dc, VREFRESH);
            if (hz >= 30 && hz <= 200)
                delay = (unsigned) (1000 / hz);
            ReleaseDC(window, dc);
        }
        if (existing && existing != (HANDLE) handle)
            return V_DD_BLT;
        if (!SetPropA(window, stereo_owner_property, (HANDLE) handle))
            return V_DD_BLT;
        if (!SetTimer(window, (UINT_PTR) handle, delay, stereo_tick)) {
            stop_stereo(handle);
            return V_DD_BLT;
        }
    }
    status = present_window(command->group, command->value.stereo.even_index);
    if (status != V_SUCCESS) {
        stop_stereo(handle);
        return status;
    }
    handle->stereo_group[0] = command->group;
    handle->stereo_group[1] = command->value.stereo.odd_group;
    handle->stereo_index[0] = command->value.stereo.even_index;
    handle->stereo_index[1] = command->value.stereo.odd_index;
    handle->stereo_frame = 1;
    return V_SUCCESS;
}

v_u32 __cdecl
V_IsBufferLost(v_handle handle, v_buffer_group group, v_u32 index)
{
    return !handle || !group || group->owner != handle || index >= group->count;
}

v_error __cdecl
V_RestoreBuffer(v_handle handle, v_buffer_group group, v_u32 index)
{
    v_error status;

    if (!handle || !group || group->owner != handle)
        return report_error(handle, V_R_RestoreBuffer, V_PARAM_ERROR);
    if (index >= group->count)
        return report_error(handle, V_R_RestoreBuffer, V_INVALID_BUFFER);
    if (plane_access(group, (unsigned) index)->borrower)
        return report_error(handle, V_R_RestoreBuffer, V_CMDBUFFER_INUSE);
    status = finish_submissions(handle);
    if (status != V_SUCCESS)
        return report_error(handle, V_R_RestoreBuffer, status);
    if (index == 0 && is_color_plane(group, 0) && (group->surface.buffer_mask & V_SURFACE_PRIMARY))
        return report_error(handle, V_R_RestoreBuffer, present_window(group, 0));
    return V_SUCCESS;
}

static int
display_rect(v_rect *out, const v_rect *requested, v_buffer_group group)
{
    if (requested) {
        *out = *requested;
    } else {
        out->left = out->top = 0;
        out->right = group->width;
        out->bottom = group->height;
    }
    return out->left >= 0 && out->top >= 0 && out->right > out->left && out->bottom > out->top
           && (unsigned) out->right <= group->width && (unsigned) out->bottom <= group->height;
}

static int
windowed_client_rect(v_handle handle, const v_rect *requested)
{
    RECT client;
    POINT origin = { 0, 0 };

    return requested && handle->window && handle->display_type == V_WINDOWED_APP
        && GetClientRect(handle->window, &client) && ClientToScreen(handle->window, &origin)
        && requested->left == origin.x && requested->top == origin.y
        && requested->right == origin.x + client.right && requested->bottom == origin.y + client.bottom;
}

v_error __cdecl
V_BltDisplayBuffer(v_handle handle, v_buffer_group dst, v_u32 dst_index, v_rect *dst_rect,
                   v_buffer_group src, v_u32 src_index, v_rect *src_rect)
{
    v_rect dr, sr;
    const unsigned short *source;
    unsigned short *target, *snapshot = NULL;
    unsigned src_width, src_height, dst_width, dst_height, pitch, x, y;
    v_error status;

    if (!handle || !src || !dst || src->owner != handle || dst->owner != handle
        || src->format != dst->format)
        return report_error(handle, V_R_BltDisplayBuffer, V_PARAM_ERROR);
    if (!is_color_plane(src, src_index) || !is_color_plane(dst, dst_index))
        return report_error(handle, V_R_BltDisplayBuffer, V_INVALID_BUFFER);
    if (plane_access(src, (unsigned) src_index)->borrower || plane_access(dst, (unsigned) dst_index)->borrower)
        return report_error(handle, V_R_BltDisplayBuffer, V_CMDBUFFER_INUSE);
    if (dst_index == 0 && (dst->surface.buffer_mask & V_SURFACE_PRIMARY)
        && windowed_client_rect(handle, dst_rect))
        dst_rect = NULL;
    if (!display_rect(&dr, dst_rect, dst) || !display_rect(&sr, src_rect, src))
        return report_error(handle, V_R_BltDisplayBuffer, V_PARAM_ERROR);
    status = finish_submissions(handle);
    if (status != V_SUCCESS)
        return report_error(handle, V_R_BltDisplayBuffer, status);
    if (!transfer_plane(src, (unsigned) src_index, 0) || !transfer_plane(dst, (unsigned) dst_index, 0))
        return report_error(handle, V_R_BltDisplayBuffer, V_DD_BLT);
    source = plane_pixels(src, (unsigned) src_index) + sr.top * src->width + sr.left;
    target = plane_pixels(dst, (unsigned) dst_index) + dr.top * dst->width + dr.left;
    src_width = (unsigned) (sr.right - sr.left);
    src_height = (unsigned) (sr.bottom - sr.top);
    dst_width = (unsigned) (dr.right - dr.left);
    dst_height = (unsigned) (dr.bottom - dr.top);
    pitch = src->width;

    if (planes_overlap(src, (unsigned) src_index, dst, (unsigned) dst_index)) {
        snapshot = allocate(src_width * src_height * sizeof(*snapshot));
        if (!snapshot)
            return report_error(handle, V_R_BltDisplayBuffer, V_ALLOC_FAILED);
        for (y = 0; y < src_height; ++y)
            for (x = 0; x < src_width; ++x)
                snapshot[y * src_width + x] = source[y * pitch + x];
        source = snapshot;
        pitch = src_width;
    }
    for (y = 0; y < dst_height; ++y) {
        const unsigned short *row = source + y * src_height / dst_height * pitch;
        for (x = 0; x < dst_width; ++x)
            target[y * dst->width + x] = row[x * src_width / dst_width];
    }
    if (snapshot)
        release(snapshot);
    if (!transfer_plane(dst, (unsigned) dst_index, 1))
        return report_error(handle, V_R_BltDisplayBuffer, V_DD_BLT);
    if (dst_index == 0 && (dst->surface.buffer_mask & V_SURFACE_PRIMARY))
        return report_error(handle, V_R_BltDisplayBuffer, present_window(dst, 0));
    return V_SUCCESS;
}

v_error __cdecl
V_ReadBuffer(v_handle handle, v_buffer_group group, v_u32 index,
             v_u32 x, v_u32 y, v_u32 width, v_u32 height,
             v_u32 output_pitch, v_u32 *output)
{
    unsigned char *destination = (unsigned char *) output;
    const unsigned short *pixels;
    unsigned row_bytes, row, pixel_bytes;
    v_error result;

    if (!handle || !group || !group->pixels || group->owner != handle || !output)
        return report_error(handle, V_R_ReadBuffer, V_PARAM_ERROR);
    if (index >= group->count)
        return report_error(handle, V_R_ReadBuffer, V_INVALID_BUFFER);
    if (plane_access(group, (unsigned) index)->borrower)
        return report_error(handle, V_R_ReadBuffer, V_CMDBUFFER_INUSE);
    if (x > group->width || width > group->width - x
        || y > group->height || height > group->height - y)
        return report_error(handle, V_R_ReadBuffer, V_PARAM_ERROR);
    pixel_bytes = ov_color_bytes(group->format);
    row_bytes = surface_row_bytes(group->format, (unsigned) width);
    if (output_pitch < row_bytes
        || (height > 1 && output_pitch > (INT_MAX - row_bytes) / (height - 1)))
        return report_error(handle, V_R_ReadBuffer, V_PARAM_ERROR);
    if (!width || !height)
        return V_SUCCESS;
    result = finish_submissions(handle);
    if (result != V_SUCCESS)
        return report_error(handle, V_R_ReadBuffer, result);
    if (!transfer_plane(group, (unsigned) index, 0))
        return report_error(handle, V_R_ReadBuffer, V_CANNOT_ISSUE_COMMANDS);
    pixels = plane_pixels(group, (unsigned) index);
    for (row = 0; row < height; ++row) {
        const unsigned short *source = pixels + (y + row) * group->width + x;
        if (indexed_texture(group->format))
            ov_pack_nibbles(destination + row * output_pitch, source, (unsigned) width);
        else
            ov_write_pixel_row(destination + row * output_pitch, source, (unsigned) width, pixel_bytes);
    }
    return V_SUCCESS;
}

static v_error
validate_surface_layout(v_buffer_group group, const struct rr_surface_layout *layout)
{
    if (!group || !layout->width || layout->height != group->height)
        return V_PARAM_ERROR;
    if (layout->format == group->format && layout->width == group->width)
        return V_SUCCESS;

    /* A 16-bit allocation can expose two 8-bit texels per storage word. */
    if (!group->surface.buffer_mask && group->count == 1 && ov_color_bytes(group->format) == 2
        && ov_color_bytes(layout->format) == 1 && layout->width == 2 * group->width)
        return V_SUCCESS;
    return V_PARAM_ERROR;
}

static v_error
validate_memory_target(v_buffer_group group, const struct rr_upload *upload)
{
    unsigned bytes, plane_size, pitch, span;

    if (!group || upload->index >= group->count)
        return V_PARAM_ERROR;
    if (!upload->format && (validate_surface_layout(group, &upload->layout) != V_SUCCESS
        || upload->width > upload->layout.width || upload->height > upload->layout.height))
        return V_PARAM_ERROR;
    bytes = ov_color_bytes(group->format);
    if (!upload->format && upload->layout.width != group->width)
        return ov_upload_span(upload->width, upload->height, 2 * group->width, 1)
               ? V_SUCCESS : V_PARAM_ERROR;
    if (!bytes) {
        pitch = surface_row_bytes(group->format, upload->width);
        return !upload->format && !upload->offset && upload->width <= group->width
               && upload->height <= group->height && ov_upload_span(pitch, upload->height, pitch, 1)
               ? V_SUCCESS : V_BAD_PIXFMT;
    }
    if (upload->format && ov_color_bytes(upload->format) != bytes)
        return V_BAD_PIXFMT;
    plane_size = group->height * group->width * bytes;
    pitch = upload->format ? upload->target_pitch : group->width * bytes;
    if (upload->offset % bytes || pitch % bytes)
        return V_PARAM_ERROR;
    span = ov_upload_span(upload->width, upload->height, pitch, bytes);
    return span && span <= plane_size && upload->offset <= plane_size - span
           ? V_SUCCESS : V_PARAM_ERROR;
}

static v_error
record_upload(v_cmdbuffer buffer, const struct rr_command *command)
{
    const struct rr_upload *upload = &command->value.upload;
    const void *data = upload->data;
    unsigned span, pixel_bytes;
    unsigned short *copy;
    struct rr_command *queued;

    pixel_bytes = ov_color_bytes(upload->format ? command->group->format : upload->layout.format);
    span = pixel_bytes ? ov_upload_span(upload->width, upload->height, upload->pitch, pixel_bytes)
                       : ov_upload_span((upload->width + 1) / 2, upload->height, upload->pitch, 1);
    if (!span)
        return V_PARAM_ERROR;
    if (upload->memory) {
        v_memory memory = upload->memory;
        ULONG_PTR base = (ULONG_PTR) V_GetMemoryObjectAddress(memory);
        ULONG_PTR address = data ? (ULONG_PTR) data : base;

        if (memory->owner != buffer->owner || span > memory->size
            || address < base || address - base > memory->size - span)
            return V_PARAM_ERROR;
        data = (const void *) address;
    }
    if (!data)
        return V_PARAM_ERROR;
    copy = allocate(upload->width * upload->height * sizeof(*copy));
    if (!copy)
        return V_ALLOC_FAILED;
    if (pixel_bytes) {
        ov_copy_texture(copy, upload->width, data, upload->pitch, upload->width, upload->height, pixel_bytes);
    } else {
        unsigned row;
        for (row = 0; row < upload->height; ++row)
            ov_unpack_nibbles(copy + row * upload->width, (const unsigned char *) data + row * upload->pitch,
                              upload->width);
    }
    queued = &buffer->commands[buffer->count++];
    ++buffer->used;
    *queued = *command;
    queued->value.upload.data = copy;
    queued->value.upload.pitch = upload->width * 2;
    queued->value.upload.memory = NULL;
    buffer->completion = V_SUCCESS;
    return V_SUCCESS;
}

static int
command_space(v_cmdbuffer buffer, unsigned words, unsigned dma)
{
    return words <= buffer->capacity - buffer->used && dma <= buffer->dma_capacity - buffer->dma_used;
}

static v_error
record_host_draw(v_cmdbuffer buffer, const struct rr_command *command)
{
    const struct rr_host_rectangle *rect = &command->value.host;
    const unsigned char *source = rect->data;
    const v_memory memory = rect->memory;
    unsigned size, i;
    unsigned char *copy;
    struct rr_command *queued;

    if (!rect->width || rect->width > OV_RASTER_PIXEL_LIMIT
        || !rect->height || rect->height > OV_RASTER_PIXEL_LIMIT
        || !rect->pitch || rect->pitch > INT_MAX / rect->height)
        return V_PARAM_ERROR;
    size = rect->pitch * rect->height;
    if (memory) {
        ULONG_PTR base = (ULONG_PTR) V_GetMemoryObjectAddress(memory);
        ULONG_PTR address = source ? (ULONG_PTR) source : base;

        if (memory->owner != buffer->owner || !base || size > memory->size
            || address < base || address - base > memory->size - size)
            return V_PARAM_ERROR;
        source = (const unsigned char *) address;
    }
    if (!source)
        return V_PARAM_ERROR;
    copy = allocate(size);
    if (!copy)
        return V_ALLOC_FAILED;
    for (i = 0; i < size; ++i)
        copy[i] = source[i];
    if (rect->kind == RR_HOST_SPRITE) {
        v_buffer_group group = command->group;
        unsigned bytes = group ? ov_color_bytes(group->format) : 0;
        unsigned capacity = bytes ? group->width * group->height * bytes : 0;
        if (!group || !bytes || rect->pixel_bytes != bytes || rect->y >= group->count || rect->x >= capacity
            || !ov_sprite_walk(copy, size, rect->u, capacity - rect->x, NULL, NULL)) {
            release(copy);
            return V_PARAM_ERROR;
        }
    }
    queued = &buffer->commands[buffer->count++];
    *queued = *command;
    queued->value.host.data = copy;
    queued->value.host.memory = NULL;
    ++buffer->used;
    buffer->completion = V_SUCCESS;
    return V_SUCCESS;
}

static v_cmdbuffer
record_destination(v_cmdbuffer buffer, unsigned words, unsigned dma)
{
    v_cmdbuffer candidate, next;
    v_handle handle = buffer->owner;

    if (command_space(buffer, words, dma))
        return buffer;
    if (!buffer->callback || buffer->in_callback)
        return NULL;
    buffer->in_callback = 1;
    ++handle->active_callbacks;
    candidate = buffer->callback(handle, buffer);
    --handle->active_callbacks;
    buffer->in_callback = 0;
    collect_released_views(handle);
    for (next = handle->buffers; next; next = next->next)
        if (next == candidate && !next->pending && !next->in_callback && command_space(next, words, dma))
            return next;
    return NULL;
}

static void
append_fifo(v_cmdbuffer buffer, unsigned port, v_u32 *words, unsigned count, unsigned owned)
{
    struct rr_command *command = &buffer->commands[buffer->count++];

    command->kind = RR_FIFO_SEGMENT;
    command->group = NULL;
    command->value.fifo.words = words;
    command->value.fifo.count = count;
    command->value.fifo.port = port;
    command->value.fifo.owned = owned;
    buffer->completion = V_SUCCESS;
}

v_u32 *__cdecl
V_AddToCmdList(v_cmdbuffer *list, v_u32 entries)
{
    v_cmdbuffer original = list ? *list : NULL;
    v_cmdbuffer buffer;
    v_u32 *words;

    if (!original || entries > INT_MAX / sizeof(*words)) {
        report_error(original ? original->owner : NULL, V_R_AddToCmdList, V_PARAM_ERROR);
        return NULL;
    }
    if (original->pending) {
        report_error(original->owner, V_R_AddToCmdList, V_CMDBUFFER_INUSE);
        return NULL;
    }
    if (!entries)
        return original->command_words + original->raw_used;
    buffer = record_destination(original, (unsigned) entries, 0);
    if (!buffer) {
        report_error(original->owner, V_R_AddToCmdList, V_CMDBUFFER_TOO_SMALL);
        return NULL;
    }
    words = buffer->command_words + buffer->raw_used;
    append_fifo(buffer, V_WORD_FIFO_PORT, words, (unsigned) entries, 0);
    buffer->raw_used += (unsigned) entries;
    buffer->used += (unsigned) entries;
    *list = buffer;
    return words;
}

v_error __cdecl
V_AddToDMAList(v_cmdbuffer *list, v_u32 port, v_memory memory, v_u32 *address, v_u32 count)
{
    v_cmdbuffer buffer = list ? *list : NULL;
    v_handle handle = buffer ? buffer->owner : NULL;
    ULONG_PTR start;
    unsigned bytes, i;
    v_u32 *copy;

    if (!buffer || port > V_SHORT_FIFO_PORT || !count || count > INT_MAX / sizeof(*copy))
        return report_error(handle, V_R_AddToDMAList, V_PARAM_ERROR);
    if (buffer->pending)
        return report_error(handle, V_R_AddToDMAList, V_CMDBUFFER_INUSE);
    bytes = (unsigned) count * sizeof(*copy);
    start = (ULONG_PTR) address;
    if (!start || bytes - 1 > ULONG_MAX - start)
        return report_error(handle, V_R_AddToDMAList, V_PARAM_ERROR);
    if (memory) {
        ULONG_PTR base = (ULONG_PTR) memory->data;

        if (memory->owner != handle || bytes > memory->size || start < base || start - base > memory->size - bytes)
            return report_error(handle, V_R_AddToDMAList, V_PARAM_ERROR);
    }
    buffer = record_destination(buffer, 0, 1);
    if (!buffer)
        return report_error(handle, V_R_AddToDMAList, V_CMDBUFFER_NO_DMAENTRIES);
    copy = allocate(bytes);
    if (!copy)
        return report_error(handle, V_R_AddToDMAList, V_ALLOC_FAILED);
    for (i = 0; i < bytes; ++i)
        ((unsigned char *) copy)[i] = ((const unsigned char *) address)[i];
    append_fifo(buffer, (unsigned) port, copy, (unsigned) count, 1);
    ++buffer->dma_used;
    *list = buffer;
    return V_SUCCESS;
}

v_error __cdecl
V_RegisterSyncCmd(v_handle handle, v_u32 command)
{
    if (!handle || (command != RR_FIFO_SYNC && rr_fifo_known_command(command)))
        return V_PARAM_ERROR;
    if (handle->pending_head)
        return V_CMDBUFFER_INUSE;
    handle->sync_command = command;
    return V_SUCCESS;
}

v_error __cdecl
openrredline_record(v_cmdbuffer *list, const struct rr_command *command)
{
    v_cmdbuffer buffer = list ? *list : NULL;
    v_error status;

    if (!buffer || !command || (command->group && (!command->group->pixels || command->group->owner != buffer->owner)))
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    if (command->kind == RR_UPLOAD || command->kind == RR_MEMORY_FILL) {
        status = validate_memory_target(command->group, &command->value.upload);
        if (status != V_SUCCESS)
            return status;
    }
    if (command->kind == RR_DRAW_TRIANGLE && !ov_triangle_valid(&command->value.triangle))
        return V_PARAM_ERROR;
    if (command->kind == RR_DRAW_SEGMENT && !ov_triangle_valid(&command->value.segment.triangle))
        return V_PARAM_ERROR;
    if (command->kind == RR_SET_RENDER_SETTING
        && (unsigned) command->value.render.kind >= OV_RENDER_SETTING_COUNT)
        return V_PARAM_ERROR;
    if ((command->kind == RR_SET_TEXTURE || command->kind == RR_SET_TEXTURE_BASIC)
        && (!has_color(command->group)
        || validate_surface_layout(command->group, &command->value.texture_attributes.layout) != V_SUCCESS
        || command->value.texture_attributes.layout.width > OV_RASTER_PIXEL_LIMIT
        || (command->kind == RR_SET_TEXTURE
            && !ov_texture_size_valid(command->value.texture_attributes.layout.width,
                                      command->value.texture_attributes.layout.height))))
        return V_PARAM_ERROR;
    if (command->kind == RR_FILL_RECTANGLE
        && (!command->group || command->value.fill.index >= command->group->count))
        return V_PARAM_ERROR;
    if (command->kind == RR_BLIT
        && (!command->group || command->value.blit.index >= command->group->count))
        return V_PARAM_ERROR;
    if (command->kind == RR_RASTER_FILL && command->group
        && (!is_color_plane(command->group, command->value.rectangle.index)
            || indexed_texture(command->group->format)))
        return V_PARAM_ERROR;
    if (command->kind == RR_SWAP_DISPLAY && !primary_back_buffer(command->group))
        return V_PARAM_ERROR;
    if (command->kind == RR_DISPLAY_BASE && !is_color_plane(command->group, command->value.plane.index))
        return V_PARAM_ERROR;
    if (command->kind == RR_STEREO_BASE) {
        v_buffer_group even = command->group, odd = command->value.stereo.odd_group;

        if (!is_color_plane(even, command->value.stereo.even_index)
            || !is_color_plane(odd, command->value.stereo.odd_index) || odd->owner != buffer->owner
            || even->width != odd->width || even->height != odd->height || even->format != odd->format
            || !ov_color_format_valid(even->format))
            return V_PARAM_ERROR;
    }
    buffer = record_destination(buffer, 1, 0);
    if (!buffer)
        return V_CMDBUFFER_TOO_SMALL;
    *list = buffer;
    if (command->kind == RR_UPLOAD)
        return record_upload(buffer, command);
    if (command->kind == RR_DRAW_HOST)
        return record_host_draw(buffer, command);
    buffer->commands[buffer->count++] = *command;
    ++buffer->used;
    buffer->completion = V_SUCCESS;
    return V_SUCCESS;
}

v_error __cdecl
openrredline_record_triangles(v_cmdbuffer *list, unsigned type, unsigned count,
                              const void *verts, int fan)
{
    v_cmdbuffer buffer = list ? *list : NULL;
    unsigned i;

    if (!buffer || !verts || !count || !ov_vertex_bytes(type))
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    if (!command_space(buffer, count, 0)) {
        ov_triangle triangle;
        if (!buffer->callback || count > buffer->capacity)
            return V_CMDBUFFER_TOO_SMALL;
        for (i = 0; i < count; ++i)
            if (!ov_triangle_from_stream(&triangle, type, verts, i, fan))
                return V_PARAM_ERROR;
        buffer = record_destination(buffer, count, 0);
        if (!buffer)
            return V_CMDBUFFER_TOO_SMALL;
    }

    /* If any vertex is invalid, none of these commands enter the queue. */
    for (i = 0; i < count; ++i) {
        struct rr_command *command = &buffer->commands[buffer->count + i];
        if (!ov_triangle_from_stream(&command->value.triangle, type, verts, i, fan))
            return V_PARAM_ERROR;
        command->kind = RR_DRAW_TRIANGLE;
        command->group = NULL;
    }
    buffer->count += count;
    buffer->used += count;
    buffer->completion = V_SUCCESS;
    *list = buffer;
    return V_SUCCESS;
}

static int
segment_from_stream(ov_triangle *segment, unsigned type, unsigned index,
                    const void *verts, unsigned stride, int packed_xy)
{
    const unsigned char *first = (const unsigned char *) verts + index * stride;
    const unsigned char *last = first + stride;
    v_xy ends[2];

    if (packed_xy) {
        const v_u32 *words = (const v_u32 *) first;
        unsigned i;

        for (i = 0; i < 2; ++i) {
            unsigned x = (unsigned) (words[i] >> 16), y = (unsigned) words[i] & 0xffffu;
            if (x > OV_RASTER_PIXEL_LIMIT || y > OV_RASTER_PIXEL_LIMIT)
                return 0;
            ends[i].x = (v_s32) (x * 65536);
            ends[i].y = (v_s32) (y * 65536);
        }
        return ov_triangle_from_vertices(segment, V_FIFO_XY, &ends[0], &ends[1], &ends[1]);
    }
    return ov_triangle_from_vertices(segment, type, first, last, last);
}

v_error __cdecl
openrredline_record_lines(v_cmdbuffer *list, unsigned type, unsigned count,
                          const void *verts, int packed_xy, unsigned inclusive)
{
    v_cmdbuffer buffer = list ? *list : NULL;
    unsigned stride = packed_xy ? sizeof(v_u32) : ov_vertex_bytes(type);
    unsigned i;

    if (!buffer || !verts || !stride || !count || count > UINT_MAX / stride - 1)
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    if (!command_space(buffer, count, 0)) {
        ov_triangle segment;
        if (!buffer->callback || count > buffer->capacity)
            return V_CMDBUFFER_TOO_SMALL;
        for (i = 0; i < count; ++i)
            if (!segment_from_stream(&segment, type, i, verts, stride, packed_xy))
                return V_PARAM_ERROR;
        buffer = record_destination(buffer, count, 0);
        if (!buffer)
            return V_CMDBUFFER_TOO_SMALL;
    }
    for (i = 0; i < count; ++i) {
        struct rr_command *command = &buffer->commands[buffer->count + i];
        if (!segment_from_stream(&command->value.segment.triangle, type, i, verts, stride, packed_xy))
            return V_PARAM_ERROR;
        command->kind = RR_DRAW_SEGMENT;
        command->group = NULL;
        command->value.segment.last_pixel = i == count - 1 && inclusive;
        command->value.segment.antialias = 0;
    }
    buffer->count += count;
    buffer->used += count;
    buffer->completion = V_SUCCESS;
    *list = buffer;
    return V_SUCCESS;
}

static void
fill_rectangle(v_buffer_group group, const struct rr_fill *fill)
{
    unsigned short *plane;
    unsigned width, height, y;

    if (fill->x >= group->width || fill->y >= group->height)
        return;
    width = group->width - fill->x;
    if (width > fill->width)
        width = fill->width;
    height = group->height - fill->y;
    if (height > fill->height)
        height = fill->height;
    plane = plane_pixels(group, fill->index);
    for (y = 0; y < height; ++y) {
        unsigned short *pixels = plane + (fill->y + y) * group->width + fill->x;
        unsigned x;
        for (x = 0; x < width; ++x)
            pixels[x] = fill->pixel;
    }
}

v_error __cdecl
openrredline_record_pair(v_cmdbuffer *list, const ov_triangle *triangles)
{
    v_cmdbuffer buffer = list ? *list : NULL;
    unsigned i;

    if (!buffer || !triangles || !ov_triangle_valid(&triangles[0]) || !ov_triangle_valid(&triangles[1]))
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    buffer = record_destination(buffer, 2, 0);
    if (!buffer)
        return V_CMDBUFFER_TOO_SMALL;
    for (i = 0; i < 2; ++i) {
        struct rr_command *command = &buffer->commands[buffer->count++];
        command->kind = RR_DRAW_TRIANGLE;
        command->group = NULL;
        command->value.triangle = triangles[i];
    }
    buffer->used += 2;
    buffer->completion = V_SUCCESS;
    *list = buffer;
    return V_SUCCESS;
}

static void
apply_state(struct rr_draw_state *draw, const struct rr_command *command)
{
    switch (command->kind) {
        case RR_INITIALIZE_STATE: {
            const struct rr_draw_state initial = { 0 };
            *draw = initial;
            ov_color_state_reset(&draw->color);
            break;
        }
        case RR_SET_DESTINATION:
        case RR_SWAP_DISPLAY:
            draw->destination = command->group;
            draw->destination_index = primary_back_buffer(command->group);
            draw->format[1] = command->group->format;
            draw->stride[1] = (unsigned) V_GetBufferLinebytes(command->group, draw->destination_index);
            break;
        case RR_SET_DESTINATION_BASE:
            draw->destination = command->group;
            draw->destination_index = command->value.plane.index;
            break;
        case RR_SET_TEXTURE:
            draw->clamp = command->value.texture_attributes.binding.clamp;
            ov_color_bind_texture(&draw->color, &command->value.texture_attributes.binding);
            draw->color.render[OV_SRC_BGR] = command->value.texture_attributes.bgr;
            draw->color.render[OV_SRC_NO_PAD] = command->value.texture_attributes.no_pad;
            /* Fall through. */
        case RR_SET_TEXTURE_BASIC:
            draw->texture = command->group;
            draw->texture_index = 0;
            draw->texture_view_width = command->value.texture_attributes.layout.width != command->group->width
                ? command->value.texture_attributes.layout.width : 0;
            if (command->kind == RR_SET_TEXTURE || !draw->format[0] || draw->texture_view_width)
                draw->format[0] = command->value.texture_attributes.layout.format;
            draw->stride[0] = (unsigned) V_GetBufferLinebytes(command->group, 0);
            if (indexed_texture(command->group->format)) {
                unsigned i;
                draw->format[0] = command->group->format;
                for (i = 0; i < 16; ++i)
                    draw->texture_palette[i] = ov_pack_color(command->value.texture_attributes.palette[i],
                                                              draw->format[0] - 4);
            }
            draw->color.render[OV_U_MASK] = draw->color.render[OV_V_MASK] = UINT_MAX;
            draw->color.render[OV_U_MULTIPLIER] = draw->color.render[OV_V_MULTIPLIER] = UINT_MAX;
            break;
        case RR_SET_TEXTURE_PALETTE: {
            unsigned i, start = command->value.texture_palette.start;
            for (i = 0; i < command->value.texture_palette.count; ++i) {
                unsigned entry = command->value.texture_palette.entries[i];
                unsigned format = command->value.texture_palette.format;
                draw->texture_palette[start + i] = format ? ov_pack_color(entry, format) : (unsigned short) entry;
            }
            break;
        }
        case RR_SET_TEXTURE_BASE:
            if (draw->texture != command->group || draw->texture_index != command->value.plane.index)
                draw->texture_view_width = 0;
            draw->texture = command->group;
            draw->texture_index = command->value.plane.index;
            if (command->value.plane.stride) {
                draw->stride[0] = command->value.plane.stride;
                draw->color.render[OV_U_MASK] = command->value.plane.masks >> 16;
                draw->color.render[OV_V_MASK] = command->value.plane.masks & 0xffffu;
                draw->color.render[OV_U_MULTIPLIER] = command->value.plane.umult;
                draw->color.render[OV_V_MULTIPLIER] = command->value.plane.vmult;
            }
            break;
        case RR_SET_DEPTH_BUFFER:
            draw->depth = command->group;
            draw->depth_index = command->group->count - 1;
            draw->stride[2] = (unsigned) V_GetBufferLinebytes(command->group, draw->depth_index);
            break;
        case RR_SET_DEPTH_BASE:
            draw->depth = command->group;
            draw->depth_index = command->value.plane.index;
            break;
        case RR_SET_BUFFER_FORMAT:
            draw->format[command->value.plane.role] = command->value.plane.format;
            break;
        case RR_SET_BUFFER_STRIDE:
            draw->stride[command->value.plane.role] = command->value.plane.stride;
            break;
        case RR_SET_CLAMP:
            draw->clamp = (draw->clamp & ~command->value.component.mask) | command->value.component.value;
            break;
        case RR_SET_COMPONENT:
            draw->color.foreground = (draw->color.foreground & ~command->value.component.mask)
                                     | command->value.component.value;
            break;
        case RR_SET_DEPTH_MODE:
            draw->depth_mode = command->value.setting;
            break;
        case RR_SET_DEPTH_WRITE:
            draw->depth_write = command->value.setting;
            break;
        case RR_SET_DEPTH_VALUE:
            draw->depth_value = command->value.setting;
            break;
        case RR_SET_SOURCE_FUNCTION:
            draw->src_func = command->value.setting;
            break;
        case RR_SET_COLOR:
            draw->color.foreground = command->value.argb;
            break;
        case RR_SET_ALPHA:
            draw->color.foreground = (draw->color.foreground & 0x00ffffffu) | (command->value.setting << 24);
            break;
        case RR_SET_BLEND_ENABLE:
            draw->color.blend = command->value.setting;
            break;
        case RR_SET_BLEND_SRC:
            draw->color.src_factor = command->value.setting;
            break;
        case RR_SET_BLEND_DST:
            draw->color.dst_factor = command->value.setting;
            break;
        case RR_SET_RENDER_SETTING:
            draw->color.render[command->value.render.kind] = command->value.render.value;
            break;
        default:
            break;
    }
}

static int
uses_depth(const struct rr_draw_state *draw)
{
    return draw->depth_write || draw->depth_mode != V_ZBUFMODE_ALWAYS;
}

static int
depth_fits(const struct rr_draw_state *draw)
{
    return draw->depth && ov_color_bytes(draw->depth->format) == 2
        && draw->depth->width == draw->destination->width
        && draw->depth->height == draw->destination->height
        && (!draw->stride[RR_DEPTH_PLANE]
            || draw->stride[RR_DEPTH_PLANE] == draw->depth->width * 2);
}

static unsigned
draw_plane_format(const struct rr_draw_state *draw, enum rr_plane_role role)
{
    v_buffer_group group = role == RR_SOURCE_PLANE ? draw->texture : draw->destination;
    return draw->format[role] ? draw->format[role] : group ? group->format : 0;
}

static int
draw_plane_fits(const struct rr_draw_state *draw, enum rr_plane_role role)
{
    v_buffer_group group = role == RR_SOURCE_PLANE ? draw->texture : draw->destination;
    unsigned index = role == RR_SOURCE_PLANE ? draw->texture_index : draw->destination_index;
    unsigned bytes;

    if (!is_color_plane(group, index) || group_borrowed(group))
        return 0;
    bytes = ov_color_bytes(group->format);
    if (!bytes) {
        return role == RR_SOURCE_PLANE && indexed_texture(draw_plane_format(draw, role))
            && (!draw->stride[role] || draw->stride[role] == surface_row_bytes(group->format, group->width));
    }
    return ov_color_bytes(draw_plane_format(draw, role)) == bytes
        && (!draw->stride[role] || draw->stride[role] == group->width * bytes);
}

static int
texture_fits(const struct rr_draw_state *draw)
{
    v_buffer_group group = draw->texture;

    if (!draw->texture_view_width)
        return draw_plane_fits(draw, RR_SOURCE_PLANE);
    return is_color_plane(group, draw->texture_index) && !group_borrowed(group)
        && ov_color_bytes(draw_plane_format(draw, RR_SOURCE_PLANE)) == 1
        && draw->stride[RR_SOURCE_PLANE] == draw->texture_view_width;
}

static int
draw_target_valid(const struct rr_draw_state *draw)
{
    if (!draw_plane_fits(draw, RR_DESTINATION_PLANE))
        return 0;
    if (uses_depth(draw) && (!depth_fits(draw) || group_borrowed(draw->depth)))
        return 0;
    if (draw->src_func == V_SRCFUNC_NOTEXTURE)
        return 1;
    return texture_fits(draw)
        && !planes_overlap(draw->texture, draw->texture_index, draw->destination, draw->destination_index);
}

static int
host_target_valid(const struct rr_draw_state *draw, const struct rr_host_rectangle *rect)
{
    if (rect->kind == RR_HOST_PALETTE || rect->kind == RR_HOST_SPRITE)
        return 1;
    if (rect->kind == RR_HOST_WARP)
        return draw->src_func != V_SRCFUNC_NOTEXTURE && draw_target_valid(draw);
    if (rect->kind == RR_HOST_COMPOSITE || rect->kind == RR_HOST_PARTICLES || rect->kind == RR_HOST_QSPANS)
        return draw_target_valid(draw);
    if (!draw_plane_fits(draw, RR_DESTINATION_PLANE))
        return 0;
    if (rect->kind == RR_HOST_BITBLT)
        return rect->pixel_bytes == ov_color_bytes(draw_plane_format(draw, RR_DESTINATION_PLANE));
    return draw_plane_fits(draw, RR_SOURCE_PLANE) && draw->texture->width * draw->texture->height >= 256
        && plane_pixels(draw->texture, draw->texture_index)
           != plane_pixels(draw->destination, draw->destination_index);
}

static int
fifo_memory(v_handle handle, struct rr_fifo_reader *reader, v_u32 opcode, int execute)
{
    v_u32 address, pitch, width, height, pattern = 0;
    unsigned index, offset, plane_size, bytes, row_bytes, port, row;
    v_buffer_group group;
    unsigned short *pixels;
    int clear = opcode == RR_FIFO_MEM_CLEAR_RECT;

    if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &address))
        return 0;
    if (opcode == RR_FIFO_MEM_WRITE) {
        if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &width))
            return 0;
        pitch = width;
        height = 1;
    } else {
        if (!rr_fifo_word(reader, V_WORD_FIFO_PORT, &pitch)
            || !rr_fifo_word(reader, V_WORD_FIFO_PORT, &width)
            || !rr_fifo_word(reader, V_WORD_FIFO_PORT, &height))
            return 0;
    }
    group = openrredline_resolve_address(handle, address, &index, &offset);
    if (!group || !width || !height || pitch < width || plane_access(group, index)->borrower)
        return 0;
    bytes = ov_color_bytes(group->format);
    row_bytes = surface_row_bytes(group->format, group->width);
    plane_size = row_bytes * group->height;
    if (width > plane_size - offset || height - 1 > (plane_size - offset - width) / pitch)
        return 0;
    if (handle->board && (bytes != 2 || ((offset | pitch | width) & 1)))
        return 0;

    port = bytes == 2 ? V_SHORT_FIFO_PORT : V_BYTE_FIFO_PORT;
    if (clear && !rr_fifo_word(reader, port, &pattern))
        return 0;
    if (clear && !execute)
        return 1;
    pixels = plane_pixels(group, index);
    for (row = 0; row < height; ++row) {
        unsigned column;

        for (column = 0; column < width; column += 4) {
            v_u32 data = pattern;
            unsigned byte;

            if (!clear && !rr_fifo_word(reader, port, &data))
                return 0;
            if (execute) {
                for (byte = 0; byte < 4 && column + byte < width; ++byte) {
                    unsigned position = offset + row * pitch + column + byte;
                    unsigned char value = (unsigned char) (data >> (byte * 8));

                    if (bytes) {
                        unsigned shift = (position % bytes) * 8;
                        unsigned short *pixel = &pixels[position / bytes];

                        *pixel = (unsigned short) ((*pixel & ~(255u << shift)) | ((unsigned) value << shift));
                    } else {
                        unsigned x = (position % row_bytes) * 2;
                        unsigned short *pair = &pixels[position / row_bytes * group->width + x];

                        pair[0] = (unsigned short) (value >> 4);
                        if (x + 1 < group->width)
                            pair[1] = (unsigned short) (value & 15u);
                    }
                }
            }
        }
        if (execute && handle->board
            && !rr_board_write(handle->board, address + row * pitch, pixels + (offset + row * pitch) / 2, width))
            return 0;
    }
    return 1;
}

static v_error execute_command(v_handle handle, const struct rr_command *command);

static int
board_lookup_valid(const struct rr_draw_state *draw)
{
    const unsigned *state = draw->color.render;

    return draw_plane_format(draw, RR_SOURCE_PLANE) == V_PIXFMT_565
        && draw_plane_format(draw, RR_DESTINATION_PLANE) == V_PIXFMT_565
        && state[OV_ALU_MODE] == V_ALUMODE_SRC && (state[OV_PLANE_MASK] & 65535u) == 65535u
        && !draw->color.blend && !state[OV_SRC_BGR] && !state[OV_DST_BGR]
        && !state[OV_FOG_ENABLE] && !state[OV_DITHER_ENABLE];
}

static int
validate_command(v_handle handle, struct rr_draw_state *draw, const struct rr_command *command)
{
    if (handle->board && (command->kind == RR_DRAW_SEGMENT
        || command->kind == RR_RASTER_FILL || command->kind == RR_RASTER_BLIT || command->kind == RR_BLIT
        || command->kind == RR_MEMORY_FILL))
        return 0;
    if (handle->board && command->kind == RR_DRAW_HOST && command->value.host.kind != RR_HOST_QSPANS
        && (command->value.host.kind != RR_HOST_LOOKUP || !board_lookup_valid(draw)))
        return 0;
    if (handle->board && (command->kind == RR_UPLOAD || command->kind == RR_FILL_RECTANGLE)
        && ov_color_bytes(command->group->format) != 2)
        return 0;
    if (group_borrowed(command->group))
        return 0;
    if (command->kind == RR_SET_DESTINATION && !has_color(command->group))
        return 0;
    if (command->kind == RR_SET_DEPTH_BUFFER && (!command->group || !command->group->has_depth))
        return 0;
    if ((command->kind == RR_SWAP_DISPLAY || command->kind == RR_DISPLAY_BASE
         || command->kind == RR_STEREO_BASE || command->kind == RR_WAIT_DISPLAY)
        && handle->display_type != V_FULLSCREEN_APP)
        return 0;
    if (command->kind == RR_DISPLAY_BASE && !is_color_plane(command->group, command->value.plane.index))
        return 0;
    if (command->kind == RR_STEREO_BASE
        && (!is_color_plane(command->group, command->value.stereo.even_index)
            || !is_color_plane(command->value.stereo.odd_group, command->value.stereo.odd_index)
            || group_borrowed(command->value.stereo.odd_group)))
        return 0;
    apply_state(draw, command);
    if ((command->kind == RR_DRAW_TRIANGLE || command->kind == RR_DRAW_SEGMENT)
        && !draw_target_valid(draw))
        return 0;
    if (command->kind == RR_DRAW_HOST && !host_target_valid(draw, &command->value.host))
        return 0;
    if (command->kind == RR_RASTER_FILL && !command->group
        && !draw_plane_fits(draw, RR_DESTINATION_PLANE))
        return 0;
    if (command->kind == RR_RASTER_BLIT && (!draw_plane_fits(draw, RR_DESTINATION_PLANE)
        || !draw_plane_fits(draw, RR_SOURCE_PLANE)))
        return 0;
    return 1;
}

struct fifo_pass {
    v_handle handle;
    struct rr_draw_state *draw;
    int execute;
};

static v_error
submit_fifo(void *context, const struct rr_command *command)
{
    struct fifo_pass *pass = context;

    if (pass->execute)
        return execute_command(pass->handle, command);
    return validate_command(pass->handle, pass->draw, command) ? V_SUCCESS : V_CANNOT_ISSUE_COMMANDS;
}

static v_error
decode_fifo(v_cmdbuffer buffer, unsigned *index, struct rr_draw_state *draw,
            int execute, struct rr_fifo_workspace *workspace)
{
    struct rr_fifo_reader reader;
    struct fifo_pass pass = { buffer->owner, draw, execute };
    const struct rr_fifo_dispatch dispatch = { buffer->owner, &pass, submit_fifo, workspace, !execute };

    reader.commands = buffer->commands;
    reader.segment = reader.end = *index;
    reader.offset = 0;
    while (reader.end < buffer->count && reader.commands[reader.end].kind == RR_FIFO_SEGMENT)
        ++reader.end;
    *index = reader.end - 1;
    while (reader.segment < reader.end) {
        v_u32 header;
        v_error result;

        if (!rr_fifo_word(&reader, V_WORD_FIFO_PORT, &header))
            return V_CANNOT_ISSUE_COMMANDS;
        if (header == buffer->owner->sync_command || header == RR_FIFO_SYNC)
            continue;
        if (header == RR_FIFO_MEM_WRITE || header == RR_FIFO_MEM_WRITE_RECT || header == RR_FIFO_MEM_CLEAR_RECT) {
            if (!fifo_memory(buffer->owner, &reader, header, execute))
                return V_CANNOT_ISSUE_COMMANDS;
        } else {
            result = rr_fifo_packet(&reader, &dispatch, header);
            if (result != V_SUCCESS)
                return result;
        }
    }
    return V_SUCCESS;
}

static v_error
validate_submission(v_cmdbuffer buffer, struct rr_fifo_workspace *workspace)
{
    struct rr_draw_state draw = buffer->owner->draw;
    unsigned i;

    /* Simulate FIFO and SDK state in their combined order before writing pixels. */
    for (i = 0; i < buffer->count; ++i) {
        const struct rr_command *command = &buffer->commands[i];

        if (command->kind == RR_FIFO_SEGMENT) {
            v_error result = decode_fifo(buffer, &i, &draw, 0, workspace);
            if (result != V_SUCCESS)
                return result;
        } else if (!validate_command(buffer->owner, &draw, command)) {
            return V_CANNOT_ISSUE_COMMANDS;
        }
    }
    return V_SUCCESS;
}

static void
draw_primitive(const struct rr_draw_state *draw, const struct rr_command *command)
{
    int segment = command->kind == RR_DRAW_SEGMENT;
    int host = command->kind == RR_DRAW_HOST;
    const ov_triangle *triangle = host ? NULL : segment ? &command->value.segment.triangle : &command->value.triangle;
    ov_texture sampler;
    ov_depth depth;
    const ov_texture *sample = NULL;
    const ov_depth *depth_test = NULL;
    v_buffer_group destination = draw->destination;
    unsigned short *pixels = plane_pixels(destination, draw->destination_index);
    unsigned width = destination->width, height = destination->height;
    ov_color_state color = draw->color;
    ov_triangle textured;

    if (draw->src_func != V_SRCFUNC_NOTEXTURE) {
        sampler.pixels = plane_pixels(draw->texture, draw->texture_index);
        sampler.width = draw->texture_view_width ? draw->texture_view_width : draw->texture->width;
        sampler.height = draw->texture->height;
        sampler.clamp = draw->clamp;
        sampler.format = draw_plane_format(draw, RR_SOURCE_PLANE);
        sampler.function = draw->src_func;
        sampler.palette = NULL;
        sampler.packed_8bit = draw->texture_view_width != 0;
        if (indexed_texture(sampler.format)) {
            sampler.format -= 4;
            sampler.palette = draw->texture_palette;
        }
        sample = &sampler;
        if (triangle && !triangle->has_uv) {
            unsigned i;
            textured = *triangle;
            textured.has_uv = 1;
            for (i = 0; i < 3; ++i) {
                textured.uv[i].x = ov_signed_word(color.render[OV_DRAW_U]);
                textured.uv[i].y = ov_signed_word(color.render[OV_DRAW_V]);
            }
            triangle = &textured;
        }
    }
    if (uses_depth(draw)) {
        depth.pixels = plane_pixels(draw->depth, draw->depth_index);
        depth.pitch = draw->depth->width;
        depth.mode = draw->depth_mode;
        depth.write = draw->depth_write;
        depth.constant = draw->depth_value;
        depth_test = &depth;
    }
    color.format = draw_plane_format(draw, RR_DESTINATION_PLANE);
    if (host) {
        const struct rr_host_rectangle *rect = &command->value.host;
        const ov_composite job = { { rect->x, rect->y, rect->width, rect->height, rect->u, rect->v, rect->data },
                                   rect->u_end, rect->v_end };
        switch (rect->kind) {
            case RR_HOST_WARP:
                ov_draw_warp(pixels, width, height, width, &job.rectangle, &color, sample, depth_test);
                break;
            case RR_HOST_COMPOSITE:
                ov_draw_composite(pixels, width, height, width, &job, &color, sample, depth_test);
                break;
            case RR_HOST_PARTICLES:
                ov_draw_particles(pixels, width, height, width, rect->data, rect->width, &color, sample, depth_test);
                break;
            case RR_HOST_QSPANS:
                ov_draw_qspans(pixels, width, height, width, rect->data, rect->width, &color, sample, depth_test);
                break;
            default:
                break;
        }
    } else if (segment) {
        ov_draw_segment(pixels, width, height, width, triangle, &color, sample, depth_test,
                        (int) command->value.segment.last_pixel, (int) command->value.segment.antialias);
    } else {
        ov_draw_triangle(pixels, width, height, width, triangle, &color, sample, depth_test);
    }
}

static unsigned
visible_axis(unsigned begin, unsigned size, unsigned limit, unsigned scissor,
             unsigned *skip)
{
    unsigned first = scissor >> 16;
    unsigned last = scissor & 0xffffu;

    *skip = first < 0x8000u && first > begin ? first - begin : 0;
    if (limit > last)
        limit = last;
    if (begin >= limit || *skip >= size || *skip >= limit - begin)
        return 0;
    if (size > limit - begin)
        size = limit - begin;
    return size - *skip;
}

static unsigned
read_render_source(const struct rr_draw_state *draw, const ov_color_state *color,
                   unsigned format, unsigned native)
{
    if (indexed_texture(format)) {
        native = draw->texture_palette[native & 15u];
        format -= 4;
    }
    return ov_sample_color(native, format, color->render);
}

static void
draw_host_pixels(const struct rr_draw_state *draw, const struct rr_host_rectangle *rect)
{
    v_buffer_group dst = draw->destination;
    unsigned short *pixels = plane_pixels(dst, draw->destination_index);
    const unsigned short *table = NULL;
    unsigned table_format = 0, skip_x, skip_y, width, height, x, y;
    ov_color_state color = draw->color;

    color.format = draw_plane_format(draw, RR_DESTINATION_PLANE);
    if (rect->kind == RR_HOST_LOOKUP) {
        table = plane_pixels(draw->texture, draw->texture_index);
        table_format = draw_plane_format(draw, RR_SOURCE_PLANE);
    }
    width = visible_axis(rect->x, rect->width, dst->width, color.render[OV_SCISSOR_X], &skip_x);
    height = visible_axis(rect->y, rect->height, dst->height, color.render[OV_SCISSOR_Y], &skip_y);
    for (y = 0; y < height; ++y) {
        unsigned row = y + skip_y;
        unsigned sy = rect->y + row;
        const unsigned char *src = (const unsigned char *) rect->data + row * rect->pitch;
        unsigned short *dest = pixels + sy * dst->width + rect->x;

        for (x = skip_x; x < skip_x + width; ++x) {
            if (table) {
                unsigned argb = read_render_source(draw, &color, table_format, table[src[x]]);
                if (!color.render[OV_ALPHA_REJECT] || (argb >> 24) > color.render[OV_ALPHA_THRESHOLD])
                    dest[x] = ov_color_write_pixel(&color, argb, dest[x], rect->x + x, sy);
            } else if (rect->pixel_bytes == 1) {
                dest[x] = src[x];
            } else {
                dest[x] = (unsigned short) (src[2 * x] | ((unsigned) src[2 * x + 1] << 8));
            }
        }
    }
}

static v_error
load_display_palette(v_handle handle, const struct rr_host_rectangle *rect)
{
    const v_u32 *colors = rect->data;
    v_buffer_group group = handle->displayed_group;
    unsigned i;

    for (i = 0; i < rect->width; ++i)
        handle->display_palette[rect->x + i] = (unsigned) colors[i] & 0x00ffffffu;
    if (group && group->format == V_PIXFMT_8I && !group_borrowed(group))
        return present_window(group, handle->displayed_index);
    return V_SUCCESS;
}

struct sprite_target {
    unsigned short *pixels;
    unsigned pixel_bytes, start;
};

static void
write_sprite_run(void *opaque, unsigned offset, const unsigned char *data, unsigned bytes)
{
    struct sprite_target *target = opaque;
    unsigned i;

    offset += target->start;
    if (target->pixel_bytes == 1) {
        for (i = 0; i < bytes; ++i)
            target->pixels[offset + i] = data[i];
    } else {
        for (i = 0; i < bytes; ++i) {
            unsigned address = offset + i;
            unsigned shift = (address & 1u) * 8;
            unsigned short *pixel = target->pixels + address / 2;
            *pixel = (unsigned short) ((*pixel & ~(255u << shift)) | ((unsigned) data[i] << shift));
        }
    }
}

static void
write_sprite(const struct rr_command *command)
{
    const struct rr_host_rectangle *sprite = &command->value.host;
    v_buffer_group group = command->group;
    struct sprite_target target = { plane_pixels(group, sprite->y), sprite->pixel_bytes, sprite->x };
    unsigned capacity = group->width * group->height * target.pixel_bytes;

    (void) ov_sprite_walk(sprite->data, sprite->pitch, sprite->u, capacity - sprite->x, write_sprite_run, &target);
}

static void
memory_rectangle(const struct rr_command *command)
{
    const struct rr_upload *area = &command->value.upload;
    v_buffer_group group = command->group;
    unsigned bytes = ov_color_bytes(group->format);
    unsigned pitch = area->format ? area->target_pitch / bytes : group->width;
    unsigned short *pixels = plane_pixels(group, area->index);

    if (!area->format && area->layout.width != group->width) {
        const unsigned short *src = area->data;
        unsigned char *dst = (unsigned char *) pixels;
        unsigned row, column;

        for (row = 0; row < area->height; ++row)
            for (column = 0; column < area->width; ++column)
                dst[row * area->layout.width + column] = (unsigned char) src[row * area->width + column];
        return;
    }
    if (area->offset)
        pixels += area->offset / bytes;

    if (command->kind == RR_UPLOAD) {
        ov_copy_texture(pixels, pitch, area->data, area->pitch, area->width, area->height, 2);
    } else {
        unsigned short value = (unsigned short) (area->pixel & (bytes == 1 ? 0xffu : 0xffffu));
        unsigned row, column;

        for (row = 0; row < area->height; ++row)
            for (column = 0; column < area->width; ++column)
                pixels[row * pitch + column] = value;
    }
}

static void
raster_rectangle(struct rr_draw_state *draw, const struct rr_command *command)
{
    const struct rr_raster_rectangle *rect = &command->value.rectangle;
    const ov_blit *bounds = &rect->bounds;
    int blit = command->kind == RR_RASTER_BLIT;
    v_buffer_group dst = command->group ? command->group : draw->destination;
    unsigned dst_index = command->group ? rect->index : draw->destination_index;
    unsigned short *dest = plane_pixels(dst, dst_index);
    const unsigned short *source = NULL;
    unsigned source_format = 0, src_pitch = 0;
    unsigned columns = bounds->width, rows = bounds->height, skip_x, skip_y, x, y;
    unsigned pattern = draw->color.render[OV_PATTERN], length = draw->color.render[OV_PATTERN_LENGTH];
    unsigned offset = draw->color.render[OV_PATTERN_OFFSET];
    unsigned foreground = draw->color.foreground, background = draw->color.render[OV_BACKGROUND_COLOR];
    unsigned mode = draw->color.render[OV_PATTERN_ENABLE] ? 1 + draw->color.render[OV_PATTERN_OPAQUE] : 0;
    int reverse_y = 0, reverse_x = 0;
    ov_color_state color = draw->color;

    color.format = command->group ? dst->format : draw_plane_format(draw, RR_DESTINATION_PLANE);
    if (command->group) {
        foreground = rect->foreground;
        background = rect->background;
        pattern = rect->pattern;
        length = rect->length;
        offset = rect->offset;
        mode = rect->pattern_mode;
    }
    if (blit) {
        v_buffer_group src = draw->texture;

        if (bounds->src_x >= src->width || bounds->src_y >= src->height)
            return;
        if (columns > src->width - bounds->src_x)
            columns = src->width - bounds->src_x;
        if (rows > src->height - bounds->src_y)
            rows = src->height - bounds->src_y;
        source = plane_pixels(src, draw->texture_index);
        src_pitch = src->width;
        source_format = draw_plane_format(draw, RR_SOURCE_PLANE);
        if (dest == source) {
            reverse_y = bounds->dst_y > bounds->src_y;
            reverse_x = bounds->dst_y == bounds->src_y && bounds->dst_x > bounds->src_x;
        }
    }
    columns = visible_axis(bounds->dst_x, columns, dst->width, color.render[OV_SCISSOR_X], &skip_x);
    rows = visible_axis(bounds->dst_y, rows, dst->height, color.render[OV_SCISSOR_Y], &skip_y);
    for (y = 0; y < rows; ++y) {
        unsigned line = (reverse_y ? rows - 1 - y : y) + skip_y;
        unsigned dy = bounds->dst_y + line;
        unsigned short *target = dest + dy * dst->width + bounds->dst_x;
        const unsigned short *src_row = source ? source + (bounds->src_y + line) * src_pitch + bounds->src_x : NULL;

        for (x = 0; x < columns; ++x) {
            unsigned column = (reverse_x ? columns - 1 - x : x) + skip_x;
            unsigned src = foreground;
            if (src_row)
                src = read_render_source(draw, &color, source_format, src_row[column]);
            if (mode && !(pattern & (0x80000000u >> ((offset + y * columns + x) % length)))) {
                if (mode == 1)
                    continue;
                src = background;
            }
            if (!color.render[OV_ALPHA_REJECT] || (src >> 24) > color.render[OV_ALPHA_THRESHOLD])
                target[column] = ov_color_write_pixel(&color, src, target[column], bounds->dst_x + column, dy);
        }
    }
    if (!command->group && mode)
        draw->color.render[OV_PATTERN_OFFSET] = (offset + columns * rows) % length;
}

static v_error
board_draw(v_handle handle, const struct rr_command *command)
{
    const struct rr_draw_state *draw = &handle->draw;
    struct rr_board_surface target, texture, depth;
    const struct rr_board_surface *source = NULL, *depth_surface = NULL;

    target.address = V_GetBufferAddress(draw->destination, draw->destination_index);
    target.width = draw->destination->width;
    target.height = draw->destination->height;
    target.pitch = V_GetBufferLinebytes(draw->destination, draw->destination_index);
    target.format = draw_plane_format(draw, RR_DESTINATION_PLANE);
    if (draw->src_func != V_SRCFUNC_NOTEXTURE) {
        texture.address = V_GetBufferAddress(draw->texture, draw->texture_index);
        texture.width = draw->texture_view_width ? draw->texture_view_width : draw->texture->width;
        texture.height = draw->texture->height;
        texture.pitch = V_GetBufferLinebytes(draw->texture, draw->texture_index);
        texture.format = draw_plane_format(draw, RR_SOURCE_PLANE);
        source = &texture;
    }
    if (uses_depth(draw)) {
        depth.address = V_GetBufferAddress(draw->depth, draw->depth_index);
        depth.width = draw->depth->width;
        depth.height = draw->depth->height;
        depth.pitch = V_GetBufferLinebytes(draw->depth, draw->depth_index);
        depth.format = draw->depth->format;
        depth_surface = &depth;
    }
    if (command->kind == RR_DRAW_HOST)
        return rr_board_qspans(handle->board, &target, source, draw->src_func, draw->clamp,
                               depth_surface, &draw->color, draw->depth_mode, draw->depth_write,
                               command->value.host.data, command->value.host.width)
            ? V_SUCCESS : V_CANNOT_ISSUE_COMMANDS;
    return rr_board_triangle(handle->board, &target, source, draw->src_func, draw->clamp,
                             depth_surface, &draw->color, draw->depth_mode, draw->depth_write,
                             draw->depth_value, &command->value.triangle) ? V_SUCCESS : V_CANNOT_ISSUE_COMMANDS;
}

static v_error
board_upload(v_handle handle, const struct rr_command *command)
{
    const struct rr_upload *area = &command->value.upload;
    v_foreignAddress address = V_GetBufferAddress(command->group, area->index) + area->offset;
    unsigned row_bytes = area->width * 2u;
    unsigned pitch = area->format ? area->target_pitch : command->group->width * 2u;
    const unsigned short *pixels = area->data;
    unsigned row;

    if (!area->format && area->layout.width != command->group->width) {
        if (!transfer_plane(command->group, area->index, 0))
            return V_CANNOT_ISSUE_COMMANDS;
        memory_rectangle(command);
        return transfer_plane(command->group, area->index, 1) ? V_SUCCESS : V_CANNOT_ISSUE_COMMANDS;
    }
    if (pitch == row_bytes)
        return rr_board_write(handle->board, address, pixels, row_bytes * area->height)
            ? V_SUCCESS : V_CANNOT_ISSUE_COMMANDS;
    for (row = 0; row < area->height; ++row)
        if (!rr_board_write(handle->board, address + row * pitch, pixels + row * area->width, row_bytes))
            return V_CANNOT_ISSUE_COMMANDS;
    return V_SUCCESS;
}

static v_error
board_fill(v_handle handle, const struct rr_command *command)
{
    const struct rr_fill *fill = &command->value.fill;
    v_buffer_group group = command->group;
    unsigned width, height, pitch = V_GetBufferLinebytes(group, fill->index);
    v_foreignAddress address = V_GetBufferAddress(group, fill->index);

    if (fill->x >= group->width || fill->y >= group->height)
        return V_SUCCESS;
    width = group->width - fill->x;
    height = group->height - fill->y;
    if (fill->width < width)
        width = fill->width;
    if (fill->height < height)
        height = fill->height;
    if (!width || !height)
        return V_SUCCESS;
    return rr_board_fill(handle->board, address + pitch * fill->y + fill->x * 2,
                         pitch, width, height, fill->pixel) ? V_SUCCESS : V_CANNOT_ISSUE_COMMANDS;
}

static v_error
board_lookup(v_handle handle, const struct rr_host_rectangle *rect)
{
    const struct rr_draw_state *draw = &handle->draw;
    v_foreignAddress base = V_GetBufferAddress(draw->destination, draw->destination_index);
    v_foreignAddress table = V_GetBufferAddress(draw->texture, draw->texture_index);
    unsigned pitch = V_GetBufferLinebytes(draw->destination, draw->destination_index);
    unsigned left, top, row;
    unsigned width = visible_axis(rect->x, rect->width, draw->destination->width,
                                  draw->color.render[OV_SCISSOR_X], &left);
    unsigned height = visible_axis(rect->y, rect->height, draw->destination->height,
                                   draw->color.render[OV_SCISSOR_Y], &top);

    if (!table || !base)
        return V_CANNOT_ISSUE_COMMANDS;
    /* Every RGB565 table entry has implicit alpha 255. */
    if (draw->color.render[OV_ALPHA_REJECT] && draw->color.render[OV_ALPHA_THRESHOLD] >= 255u)
        return V_SUCCESS;
    for (row = top; width && row < top + height; ++row) {
        const unsigned char *input = (const unsigned char *) rect->data + row * rect->pitch + left;
        v_foreignAddress address = base + (rect->y + row) * pitch + (rect->x + left) * 2u;

        if (!rr_board_lookup(handle->board, table, address, input, width))
            return V_CANNOT_ISSUE_COMMANDS;
    }
    return V_SUCCESS;
}

static v_error
execute_command(v_handle handle, const struct rr_command *command)
{
    switch (command->kind) {
        case RR_UPLOAD:
            if (handle->board)
                return board_upload(handle, command);
            /* Fall through. */
        case RR_MEMORY_FILL:
            memory_rectangle(command);
            break;
        case RR_FILL_RECTANGLE:
            if (handle->board)
                return board_fill(handle, command);
            fill_rectangle(command->group, &command->value.fill);
            break;
        case RR_RASTER_FILL:
        case RR_RASTER_BLIT:
            raster_rectangle(&handle->draw, command);
            break;
        case RR_BLIT:
            ov_blit_plane(plane_pixels(command->group, command->value.blit.index),
                          command->group->width, command->group->height,
                          &command->value.blit.operation);
            break;
        case RR_SWAP_DISPLAY: {
            v_error status = present_window(command->group, 1);
            if (status != V_SUCCESS) {
                return status;
            }
            stop_stereo(handle);
            swap_planes(command->group, 0, 1);
            handle->displayed_index = 0;
            apply_state(&handle->draw, command);
            break;
        }
        case RR_DISPLAY_BASE: {
            v_error status = present_window(command->group, command->value.plane.index);
            if (status != V_SUCCESS) {
                return status;
            }
            stop_stereo(handle);
            break;
        }
        case RR_STEREO_BASE: {
            v_error status = begin_stereo(handle, command);
            if (status != V_SUCCESS) {
                return status;
            }
            break;
        }
        case RR_WAIT_DISPLAY:
            if (!GdiFlush()) {
                return V_DD_BLT;
            }
            break;
        case RR_FRAME_MARKER: {
            static const char digits[] = "0123456789ABCDEF";
            char marker[] = "OpenRRedline frame 0x00000000\r\n";
            unsigned i;

            for (i = 0; i < 8; ++i)
                marker[21 + i] = digits[(command->value.setting >> (28 - i * 4)) & 15u];
            OutputDebugStringA(marker);
            break;
        }
        case RR_DRAW_TRIANGLE:
            if (handle->board)
                return board_draw(handle, command);
            /* Fall through. */
        case RR_DRAW_SEGMENT:
            draw_primitive(&handle->draw, command);
            break;
        case RR_DRAW_HOST:
            if (handle->board)
                return command->value.host.kind == RR_HOST_QSPANS
                    ? board_draw(handle, command) : board_lookup(handle, &command->value.host);
            if (command->value.host.kind == RR_HOST_PALETTE) {
                v_error status = load_display_palette(handle, &command->value.host);
                if (status != V_SUCCESS) {
                    return status;
                }
            } else if (command->value.host.kind == RR_HOST_SPRITE) {
                write_sprite(command);
            } else if (command->value.host.kind == RR_HOST_BITBLT || command->value.host.kind == RR_HOST_LOOKUP) {
                draw_host_pixels(&handle->draw, &command->value.host);
            } else {
                draw_primitive(&handle->draw, command);
            }
            break;
        default:
            apply_state(&handle->draw, command);
            break;
    }
    return V_SUCCESS;
}

static v_error
execute_submission(v_handle handle, v_cmdbuffer buffer)
{
    struct rr_fifo_workspace workspace = { NULL, 0 };
    unsigned i;
    v_error status = validate_submission(buffer, &workspace);

    if (status != V_SUCCESS) {
        if (workspace.words)
            release(workspace.words);
        return status;
    }
    for (i = 0; i < buffer->count; ++i) {
        const struct rr_command *command = &buffer->commands[i];

        if (command->kind == RR_FIFO_SEGMENT)
            status = decode_fifo(buffer, &i, &handle->draw, 1, &workspace);
        else
            status = execute_command(handle, command);
        if (status != V_SUCCESS)
            break;
    }
    if (status == V_SUCCESS && handle->board && !rr_board_flush(handle->board))
        status = V_CANNOT_ISSUE_COMMANDS;
    if (workspace.words)
        release(workspace.words);
    V_ResetCmdBuffer(buffer);
    return status;
}

static v_error
advance_submission(v_handle handle)
{
    v_cmdbuffer buffer = handle->pending_head;
    v_error result;

    handle->pending_head = buffer->pending_next;
    if (!handle->pending_head)
        handle->pending_tail = NULL;
    buffer->pending = 0;
    buffer->pending_next = NULL;
    result = execute_submission(handle, buffer);
    if (result != V_SUCCESS)
        V_ResetCmdBuffer(buffer);
    buffer->completion = result;
    return result;
}

static v_error
finish_submissions(v_handle handle)
{
    v_error result = V_SUCCESS;

    while (handle->pending_head) {
        v_error next = advance_submission(handle);
        if (result == V_SUCCESS)
            result = next;
    }
    return result;
}

v_error __cdecl
V_IssueCmdBuffer(v_handle handle, v_cmdbuffer buffer)
{
    v_error result;

    if (!handle || !buffer || buffer->owner != handle)
        return report_error(handle, V_R_IssueCmdBuffer, V_PARAM_ERROR);
    if (buffer->pending)
        return report_error(handle, V_R_IssueCmdBuffer, V_CMDBUFFER_INUSE);
    result = finish_submissions(handle);
    if (result == V_SUCCESS)
        result = execute_submission(handle, buffer);
    return report_error(handle, V_R_IssueCmdBuffer, result);
}

v_error __cdecl
V_IssueCmdBufferAsync(v_handle handle, v_cmdbuffer buffer)
{
    if (!handle || !buffer || buffer->owner != handle)
        return report_error(handle, V_R_IssueCmdBufferAsync, V_PARAM_ERROR);
    if (buffer->pending)
        return report_error(handle, V_R_IssueCmdBufferAsync, V_CMDBUFFER_INUSE);
    buffer->completion = V_SUCCESS;
    if (!buffer->count)
        return V_SUCCESS;
    buffer->pending = 1;
    if (handle->pending_tail)
        handle->pending_tail->pending_next = buffer;
    else
        handle->pending_head = buffer;
    handle->pending_tail = buffer;
    return V_SUCCESS;
}

v_u32 __cdecl
V_QueryCmdBuffer(v_handle handle, v_cmdbuffer buffer)
{
    if (!handle || !buffer || buffer->owner != handle)
        return report_error(handle, V_R_QueryCmdBuffer, V_PARAM_ERROR);
    if (buffer->pending)
        (void) advance_submission(handle);
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    return buffer->completion == V_SUCCESS ? V_CMDBUFFER_AVAIL : (v_u32) report_error(handle, V_R_QueryCmdBuffer, buffer->completion);
}
