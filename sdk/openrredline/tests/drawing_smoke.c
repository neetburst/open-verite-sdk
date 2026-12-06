/* SPDX-License-Identifier: MIT */
#include <openrredline/redline.h>

#define WIDTH 12
#define HEIGHT 8
#define FIXED(n) ((n) * 65536L)

static int callback_seen;

static void __cdecl
capture_error(v_handle handle, vl_routine origin, vl_error error, int detail)
{
    if (!handle && origin == VL_R_OpenVerite && error == VL_PARAM_ERROR && !detail)
        ++callback_seen;
}

static int
check_errors(void)
{
    vl_error error;
    vl_routine origin;
    int detail;
    char name[32], text[32], unknown[] = "unsupported-test-extension";

    return VL_GetLastError(&error, &origin, &detail) == VL_NO_ERROR
        && VL_RegisterErrorHandler(capture_error) == VL_SUCCESS && VL_GetErrorHandler() == capture_error
        && VL_OpenVerite(NULL, NULL) == VL_PARAM_ERROR && callback_seen == 1
        && VL_GetLastError(&error, &origin, &detail) == VL_SUCCESS && error == VL_PARAM_ERROR
        && origin == VL_R_OpenVerite && !detail
        && VL_GetFunctionName(origin, name, sizeof(name)) == VL_SUCCESS && !lstrcmpA(name, "VL_OpenVerite")
        && VL_GetErrorText(error, text, sizeof(text)) == VL_SUCCESS && text[0]
        && !VL_GetExtensionFunction(unknown) && VL_RegisterErrorHandler(NULL) == VL_SUCCESS
        && !VL_GetErrorHandler();
}

static int
check_shapes(v_handle handle, v_cmdbuffer commands, v_surface *surface)
{
    v_xy middle = { FIXED(4), FIXED(2) };
    v_xy dot = { FIXED(1), FIXED(1) };
    v_xy span_start = { FIXED(6), FIXED(4) }, span_delta = { FIXED(10), 0 };
    v_u32 line[] = { V_FIFO_PACK_XY(1, 5), V_FIFO_PACK_XY(4, 5), V_FIFO_PACK_XY(4, 7) };
    unsigned short pixels[HEIGHT][WIDTH];

    if (VL_ContextInit(&commands) != VL_SUCCESS || VL_InstallDstBuffer(&commands, surface) != VL_SUCCESS
        || VL_FillBuffer(&commands, surface, 0, 0, 0, WIDTH, HEIGHT, 0) != VL_SUCCESS
        || VL_SetFGColorARGB(&commands, 0xff00ff00u) != VL_SUCCESS
        || VL_Dot(&commands, V_FIFO_XY, (v_u32 *) &dot) != VL_SUCCESS
        || VL_SetFGColorARGB(&commands, 0xffff0000u) != VL_SUCCESS
        || VL_Rectangle(&commands, V_FIFO_XY, FIXED(4), FIXED(2), (v_u32 *) &middle) != VL_SUCCESS
        || VL_SetFGColorARGB(&commands, 0xff0000ffu) != VL_SUCCESS
        || VL_Span(&commands, V_FIFO_XY, (v_u32 *) &span_start, (v_u32 *) &span_delta) != VL_SUCCESS
        || VL_SetFGColorARGB(&commands, 0xffffffffu) != VL_SUCCESS
        || VL_IntPolyline(&commands, V_FIFO_LAST_PIXEL_OMIT, 2, line) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        return 0;
    if (V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, WIDTH, HEIGHT, WIDTH * 2, (v_u32 *) pixels) != V_SUCCESS)
        return 0;
    return pixels[1][1] == 0x07e0 && pixels[1][2] == 0xf800 && pixels[2][5] == 0xf800
        && pixels[3][2] == 0 && pixels[4][5] == 0 && pixels[4][6] == 0x001f
        && pixels[4][9] == 0x001f && pixels[4][10] == 0 && pixels[5][1] == 0xffff
        && pixels[5][4] == 0xffff && pixels[6][4] == 0xffff && pixels[7][4] == 0;
}

static int
check_indexed(v_handle handle, v_cmdbuffer commands, v_surface *surface)
{
    v_surface *map;
    v_memory coordinates;
    v_u32 upload[1] = { 0x00003412u };
    v_u32 palette[] = { 0xffff0000u, 0xff00ff00u, 0xff0000ffu, 0xffffffffu };
    v_u32 raw[1] = { 0 };
    v_u32 *uv;
    unsigned short pixels[2][2];

    if (VL_CreateSurface(handle, &map, 0, 1, V_PIXFMT_4I_565, 2, 2) != VL_SUCCESS
        || V_GetBufferLinebytes(map->buffer_group, 0) != 1
        || VL_SetSurfaceTexturePalette(map, 1, 4, palette) != VL_SUCCESS)
        return 0;
    coordinates = V_AllocLockedMem(handle, 8 * sizeof(v_u32));
    if (!coordinates)
        return 0;
    uv = V_GetMemoryObjectAddress(coordinates);
    uv[0] = 0; uv[1] = 0; uv[2] = 32768; uv[3] = 0;
    uv[4] = 0; uv[5] = 32768; uv[6] = 32768; uv[7] = 32768;
    if (VL_LoadBuffer(&commands, map, 0, 1, 2, 2, NULL, upload) != VL_SUCCESS
        || VL_InstallTextureMap(&commands, map) != VL_SUCCESS
        || VL_SetSrcFunc(&commands, V_SRCFUNC_REPLACE) != VL_SUCCESS
        || VL_Warp(&commands, 0, 0, 2, 2, 0, 0, coordinates) != VL_SUCCESS
        || V_FreeLockedMem(handle, coordinates) != V_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        return 0;
    if (V_ReadBuffer(handle, map->buffer_group, 0, 0, 0, 2, 2, 1, raw) != V_SUCCESS
        || V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, 2, 2, 4, (v_u32 *) pixels) != V_SUCCESS)
        return 0;
    return raw[0] == 0x3412u && pixels[0][0] == 0xf800 && pixels[0][1] == 0x07e0
        && pixels[1][0] == 0x001f && pixels[1][1] == 0xffff;
}

static int
check_packets(v_handle handle, v_cmdbuffer commands, v_surface *surface)
{
    v_memory data = V_AllocLockedMem(handle, 64);
    v_foreignAddress base = V_GetBufferAddress(surface->buffer_group, 0);
    v_u32 *words;
    unsigned short pixels[HEIGHT][WIDTH];

    if (!data || VL_ContextInit(&commands) != VL_SUCCESS || VL_InstallDstBuffer(&commands, surface) != VL_SUCCESS
        || VL_FillBuffer(&commands, surface, 0, 0, 0, WIDTH, HEIGHT, 0) != VL_SUCCESS)
        return 0;
    words = V_GetMemoryObjectAddress(data);
    words[0] = 4;
    words[1] = 0xf8000000u;
    words[2] = 0x000007e0u;
    words[3] = 0;
    if (VL_MemWriteSprite(&commands, base + 2, V_PIXFMT_565, 12, data) != VL_PARAM_ERROR
        || VL_MemWriteSprite(&commands, base + 2, V_PIXFMT_565, 16, data) != VL_SUCCESS)
        return 0;
    words[0] = 0xff0000ffu;
    words[1] = 0xffffffffu;
    if (VL_CompositeRect(&commands, V_PIXFMT_8888, 3, 0, 2, 1, 0, 0, 65536, 65536, data) != VL_SUCCESS)
        return 0;
    words[0] = V_FIFO_PACK_XY(1, 2);
    words[1] = V_FIFO_PACK_XY(3, 2);
    words[2] = 0;
    words[3] = 0xff00ff00u;
    if (VL_Particles(&commands, 1, data) != VL_SUCCESS)
        return 0;
    words[0] = words[1] = words[2] = words[3] = 0;
    words[4] = V_FIFO_PACK_XY(6, 4);
    words[5] = 3;
    words[6] = words[7] = words[9] = 0;
    words[8] = 0x800000u;
    if (VL_SetFGColorARGB(&commands, 0xffff0000u) != VL_SUCCESS
        || VL_QSpan(&commands, 1, data) != VL_SUCCESS
        || V_FreeLockedMem(handle, data) != V_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, WIDTH, HEIGHT, WIDTH * 2, (v_u32 *) pixels) != V_SUCCESS)
        return 0;
    return pixels[0][0] == 0 && pixels[0][1] == 0xf800 && pixels[0][2] == 0x07e0
        && pixels[0][3] == 0x001f && pixels[0][4] == 0xffff && pixels[2][1] == 0x07e0
        && pixels[3][3] == 0x07e0 && pixels[4][1] == 0 && pixels[4][5] == 0
        && pixels[4][6] == 0xf800 && pixels[4][8] == 0xf800 && pixels[4][9] == 0;
}

static int
check_drawing(void)
{
    v_handle handle;
    v_surface *target, *source, *view;
    v_cmdbuffer commands;
    v_foreignAddress target_base, source_base;
    v_u32 upload[2] = { 0x07e0f800u, 0xffff001fu };
    unsigned short pixels[HEIGHT][WIDTH];

    if (!check_errors() || VL_OpenVerite(NULL, &handle) != VL_SUCCESS || !VL_GetExtensions(handle))
        return 1;
    commands = V_CreateCmdBuffer(handle, 0, 0);
    if (!commands || VL_CreateSurface(handle, &target, 0, 1, V_PIXFMT_565, WIDTH, HEIGHT) != VL_SUCCESS
        || VL_CreateSurface(handle, &source, 0, 1, V_PIXFMT_565, 2, 2) != VL_SUCCESS)
        return 2;
    target_base = V_GetBufferAddress(target->buffer_group, 0);
    source_base = V_GetBufferAddress(source->buffer_group, 0);
    if (VL_PointSurface(handle, &view, 0, 1, V_PIXFMT_565, WIDTH, HEIGHT, target_base) != VL_SUCCESS
        || VL_MemWriteRect(&commands, source_base, 4, NULL, upload, V_PIXFMT_565, 4, 2, 2) != VL_SUCCESS
        || VL_MemFillRect(&commands, target_base + 2, WIDTH * 2, 0x0841, V_PIXFMT_565, 2, 2) != VL_SUCCESS
        || VL_BitfillNoPat(&commands, view, 0, 0xff0000u, 4, 0, 2, 2) != VL_SUCCESS
        || VL_BitfillPatTransparent(&commands, target, 0, 0x00ff00u, 0x80000000u, 2, 0, 7, 0, 4, 1) != VL_SUCCESS)
        return 3;
    upload[0] = upload[1] = 0;
    if (VL_SetSrcBase(&commands, source_base) != VL_SUCCESS
        || VL_SetDstBase(&commands, target_base) != VL_SUCCESS
        || VL_SetSrcFmt(&commands, V_PIXFMT_565) != VL_SUCCESS
        || VL_SetDstFmt(&commands, V_PIXFMT_565) != VL_SUCCESS
        || VL_SetSrcStride(&commands, V_GetBufferStride(source->buffer_group, 0)) != VL_SUCCESS
        || VL_SetDstStride(&commands, V_GetBufferStride(target->buffer_group, 0)) != VL_SUCCESS
        || VL_Bitblt(&commands, 0, 3, 2, 2, 0, 0) != VL_SUCCESS
        || VL_SetSrcBase(&commands, target_base) != VL_SUCCESS
        || VL_SetSrcStride(&commands, V_GetBufferStride(target->buffer_group, 0)) != VL_SUCCESS
        || VL_Bitblt(&commands, 1, 3, 2, 2, 0, 3) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        return 4;
    if (V_ReadBuffer(handle, target->buffer_group, 0, 0, 0, WIDTH, HEIGHT, WIDTH * 2, (v_u32 *) pixels) != V_SUCCESS)
        return 5;
    if (pixels[0][0] != 0 || pixels[0][1] != 0x0841 || pixels[1][2] != 0x0841 || pixels[1][3] != 0
        || pixels[0][4] != 0xf800 || pixels[1][5] != 0xf800 || pixels[1][6] != 0
        || pixels[0][7] != 0x07e0 || pixels[0][8] != 0 || pixels[0][9] != 0x07e0
        || pixels[3][0] != 0xf800 || pixels[3][1] != 0xf800 || pixels[3][2] != 0x07e0
        || pixels[4][0] != 0x001f || pixels[4][1] != 0x001f || pixels[4][2] != 0xffff)
        return 6;
    if (!check_shapes(handle, commands, target))
        return 7;
    if (!check_indexed(handle, commands, target))
        return 8;
    if (!check_packets(handle, commands, target))
        return 10;
    if (VL_DestroySurface(handle, view) != VL_SUCCESS || VL_CloseVerite(handle) != VL_SUCCESS)
        return 9;
    return 0;
}

void WINAPI
openrredline_drawing_entry(void)
{
    int status = check_drawing();
    if (!status) {
        static const char message[] = "OpenRRedline address transfers, fills, primitives and indexed warp passed.\r\n";
        DWORD written;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    }
    ExitProcess((UINT) status);
}
