/* SPDX-License-Identifier: MIT */
#include <openrredline/redline.h>

#include "../../shared/tests/texture_pixels.h"

enum { UPLOAD_PITCH = 6, READ_PITCH = 14, PADDING = 0x7bef };

#define FIX(i) ((i) * 65536L)
#define SAY(stream, message) say(stream, message, sizeof(message) - 1)

static void
say(DWORD stream, const char *message, DWORD length)
{
    DWORD written;
    WriteFile(GetStdHandle(stream), message, length, &written, NULL);
}

static int
check_frame(v_handle handle, const v_surface *surface, int second)
{
    union {
        v_u32 alignment;
        v_u16 pixels[TEST_FRAME_SIDE][READ_PITCH];
    } frame;
    unsigned x, y;

    for (y = 0; y < TEST_FRAME_SIDE; ++y)
        for (x = 0; x < READ_PITCH; ++x)
            frame.pixels[y][x] = PADDING;
    if (V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, TEST_FRAME_SIDE, TEST_FRAME_SIDE,
                     sizeof(frame.pixels[0]), &frame.alignment) != V_SUCCESS)
        return 0;
    for (y = 0; y < TEST_FRAME_SIDE; ++y)
        for (x = 0; x < READ_PITCH; ++x)
            if (frame.pixels[y][x] != (x >= TEST_FRAME_SIDE ? PADDING :
                                      texture_expected((int) x, (int) y, second)))
                return 0;
    return 1;
}

static int
check_reinterpreted_texture(v_handle handle, v_cmdbuffer *commands, v_surface *target)
{
    v_surface *texture;
    union {
        v_u32 alignment;
        unsigned char alpha[8][12];
        v_u16 pixels[8][4];
    } source, backing;
    union {
        v_u32 alignment;
        v_u16 pixels[6];
    } frame;
    v_xyuv left[] = { { FIX(2), FIX(2), 0, FIX(1) / 4 }, { FIX(6), FIX(2), 0, FIX(1) / 4 },
                      { FIX(2), FIX(6), 0, FIX(1) / 4 } };
    v_xyuv right[] = { { FIX(7), FIX(2), FIX(1) / 8, FIX(1) / 4 },
                       { FIX(11), FIX(2), FIX(1) / 8, FIX(1) / 4 },
                       { FIX(7), FIX(6), FIX(1) / 8, FIX(1) / 4 } };
    unsigned x, y;

    for (y = 0; y < 8; ++y)
        for (x = 0; x < 12; ++x)
            source.alpha[y][x] = x < 8 ? (((x + y) & 1u) ? 255 : 0) : 0x7b;

    if (VL_CreateSurface(handle, &texture, 0, 1, V_PIXFMT_565, 4, 8) != VL_SUCCESS)
        return 0;
    texture->pixel_fmt = V_PIXFMT_8A;
    texture->width = 9;
    if (VL_LoadBuffer(commands, texture, 0, 12, 8, 8, NULL, &source.alignment) != VL_PARAM_ERROR)
        return 0;
    texture->width = 8;
    if (VL_ContextInit(commands) != VL_SUCCESS
        || VL_InstallDstBuffer(commands, target) != VL_SUCCESS
        || VL_FillBuffer(commands, target, 0, 0, 0, TEST_FRAME_SIDE, TEST_FRAME_SIDE, TEST_BACKGROUND) != VL_SUCCESS
        || VL_LoadBuffer(commands, texture, 0, 12, 8, 8, NULL, &source.alignment) != VL_SUCCESS
        || VL_InstallTextureMapBasic(commands, texture) != VL_SUCCESS
        || VL_SetSrcFunc(commands, V_SRCFUNC_REPLACE) != VL_SUCCESS
        || VL_SetTranspReject(commands, 1) != VL_SUCCESS
        || VL_SetAlphaThreshold(commands, 128) != VL_SUCCESS
        || VL_Triangle(commands, V_FIFO_XYUV, (v_u32 *) &left[0], (v_u32 *) &left[1],
                       (v_u32 *) &left[2]) != VL_SUCCESS
        || VL_Triangle(commands, V_FIFO_XYUV, (v_u32 *) &right[0], (v_u32 *) &right[1],
                       (v_u32 *) &right[2]) != VL_SUCCESS)
        return 0;

    texture->width = 4;
    texture->pixel_fmt = V_PIXFMT_565;
    source.alpha[0][1] = 0;
    if (V_IssueCmdBuffer(handle, *commands) != V_SUCCESS
        || V_ReadBuffer(handle, texture->buffer_group, 0, 0, 0, 4, 8, 8, &backing.alignment) != V_SUCCESS
        || V_ReadBuffer(handle, target->buffer_group, 0, 3, 3, 6, 1, 12, &frame.alignment) != V_SUCCESS)
        return 0;
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 4; ++x)
            if (backing.pixels[y][x] != ((y & 1u) ? 0x00ff : 0xff00))
                return 0;
    return frame.pixels[0] == TEST_BACKGROUND && frame.pixels[5] == 0xffff
        && VL_DestroySurface(handle, texture) == VL_SUCCESS;
}

static int
check_texture_view_address(v_handle handle, v_cmdbuffer *commands, v_surface *target)
{
    v_buffer_group backing, view;
    v_foreignAddress address;
    v_u16 *texture;
    union {
        v_u32 alignment;
        v_u16 pixels[16];
    } frame;
    v_xyuv vertices[] = {
        { FIX(2), FIX(2), 0, 0 }, { FIX(8), FIX(2), 0, 0 }, { FIX(2), FIX(8), 0, 0 }
    };
    unsigned i;

    if (V_CreateBufferGroup(handle, &backing, NULL, 0, 1, V_PIXFMT_565, 4, 8) != V_SUCCESS)
        return 0;
    address = V_GetBufferAddress(backing, 0) + 32;
    if (V_PointBufferGroup(handle, &view, NULL, 0, 1, V_PIXFMT_565, 4, 4, address) != V_SUCCESS)
        return 0;
    texture = V_LockBuffer(handle, view, 0);
    if (!texture)
        return 0;
    for (i = 0; i < 16; ++i)
        texture[i] = 0xf81f;

    if (V_UnlockBuffer(handle, view, 0) != V_SUCCESS
        || VL_ContextInit(commands) != VL_SUCCESS
        || VL_InstallDstBuffer(commands, target) != VL_SUCCESS
        || VL_SetSrcFmt(commands, V_PIXFMT_565) != VL_SUCCESS
        || VL_SetSrcStride(commands, V_Stride(handle, 8)) != VL_SUCCESS
        || VL_SetSrcBase(commands, address) != VL_SUCCESS
        || VL_SetSrcFunc(commands, V_SRCFUNC_REPLACE) != VL_SUCCESS
        || VL_Triangle(commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                       (v_u32 *) &vertices[2]) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, *commands) != V_SUCCESS
        || V_ReadBuffer(handle, target->buffer_group, 0, 3, 3, 1, 1, 2, &frame.alignment) != V_SUCCESS)
        return 0;
    return frame.pixels[0] == 0xf81f
        && V_DestroyBufferGroup(handle, view) == V_SUCCESS
        && V_DestroyBufferGroup(handle, backing) == V_SUCCESS;
}

static int
run_texture(void)
{
    v_handle handle;
    v_cmdbuffer commands;
    v_surface *target;
    v_surface *textures[2];
    v_xyuv vertices[] = {
        { FIX(2), FIX(2), -32768L, -32768L },
        { FIX(10), FIX(2), 98304L, -32768L },
        { FIX(2), FIX(10), -32768L, 98304L }
    };
    union {
        v_u32 alignment;
        v_u16 pixels[TEST_TEXTURE_SIDE * UPLOAD_PITCH];
    } source;
    int pass, result = 1;

    if (VL_OpenVerite(NULL, &handle) != VL_SUCCESS)
        return result;
    commands = V_CreateCmdBuffer(handle, 0, 0);
    if (!commands || VL_CreateSurface(handle, &target, 0, 1, V_PIXFMT_565, TEST_FRAME_SIDE,
                                      TEST_FRAME_SIDE) != VL_SUCCESS)
        goto cleanup;
    for (pass = 0; pass < 2; ++pass)
        if (VL_CreateSurface(handle, &textures[pass], 0, 1, V_PIXFMT_565,
                             TEST_TEXTURE_SIDE, TEST_TEXTURE_SIDE) != VL_SUCCESS)
            goto cleanup;

    result = 2;
    if (VL_VertexSize(V_FIFO_XYUV) != sizeof(vertices[0])
        || VL_InstallDstBuffer(&commands, target) != VL_SUCCESS
        || VL_SetSrcFilter(&commands, V_SRCFILTER_BILINEAR + 1) != VL_PARAM_ERROR
        || VL_SetSrcFilter(&commands, V_SRCFILTER_POINT) != VL_SUCCESS
        || VL_SetSrcFunc(&commands, V_SRCFUNC_REPLACE) != VL_SUCCESS)
        goto cleanup;

    for (pass = 0; pass < 2; ++pass) {
        v_memory memory = NULL;
        v_u32 *address = &source.alignment;
        v_u16 *words;
        unsigned x, y;
        unsigned pitch = UPLOAD_PITCH * sizeof(*words);

        result = 3;
        if (!pass) {
            memory = V_AllocLockedMem(handle, sizeof(source) + sizeof(v_u32));
            if (!memory)
                goto cleanup;
            address = V_GetMemoryObjectAddress(memory) + 1;
            if (VL_LoadBuffer(&commands, textures[pass], 0, pitch, TEST_TEXTURE_SIDE,
                              TEST_TEXTURE_SIDE, memory, address + 2) != VL_PARAM_ERROR)
                goto cleanup;
        }
        words = (v_u16 *) address;
        for (y = 0; y < TEST_TEXTURE_SIDE; ++y)
            for (x = 0; x < UPLOAD_PITCH; ++x)
                words[y * UPLOAD_PITCH + x] = x < TEST_TEXTURE_SIDE ? texture_texel(x, y, pass) : PADDING;

        if (VL_LoadBuffer(&commands, textures[pass], 0, pitch, TEST_TEXTURE_SIDE,
                          TEST_TEXTURE_SIDE, memory, address) != VL_SUCCESS
            || V_DestroyBufferGroup(handle, textures[pass]->buffer_group) != V_CMDBUFFER_INUSE)
            goto cleanup;
        words[0] = 0;
        if (memory && V_FreeLockedMem(handle, memory) != V_SUCCESS)
            goto cleanup;

        result = 4;
        if (VL_SetSurfaceClamp(textures[pass], (v_u32) pass, 0) != VL_SUCCESS
            || VL_InstallTextureMap(&commands, textures[pass]) != VL_SUCCESS
            || VL_SetSurfaceClamp(textures[pass], 0, 1) != VL_SUCCESS
            || VL_FillBuffer(&commands, target, 0, 0, 0, TEST_FRAME_SIDE,
                             TEST_FRAME_SIDE, TEST_BACKGROUND) != VL_SUCCESS
            || VL_Triangle(&commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                           (v_u32 *) &vertices[2]) != VL_SUCCESS
            || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
            goto cleanup;
        result = 5;
        if (!check_frame(handle, target, pass))
            goto cleanup;
    }

    result = 6;
    if (VL_DestroySurface(handle, textures[1]) != VL_SUCCESS
        || VL_FillBuffer(&commands, target, 0, 0, 0, TEST_FRAME_SIDE, TEST_FRAME_SIDE, 0) != VL_SUCCESS
        || VL_Triangle(&commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                       (v_u32 *) &vertices[2]) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_CANNOT_ISSUE_COMMANDS
        || !check_frame(handle, target, 1))
        goto cleanup;
    V_ResetCmdBuffer(commands);
    result = 8;
    if (!check_reinterpreted_texture(handle, &commands, target))
        goto cleanup;
    result = 9;
    if (!check_texture_view_address(handle, &commands, target))
        goto cleanup;
    result = 0;

cleanup:
    if (VL_CloseVerite(handle) != VL_SUCCESS && !result)
        result = 7;
    return result;
}

void WINAPI
openrredline_texture_entry(void)
{
    int result = run_texture();

    if (result)
        SAY(STD_ERROR_HANDLE, "OpenRRedline RGB565 texture smoke failed.\r\n");
    else
        SAY(STD_OUTPUT_HANDLE, "OpenRRedline RGB565 texture smoke passed.\r\n");
    ExitProcess((UINT) result);
}
