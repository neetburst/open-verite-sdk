/* SPDX-License-Identifier: MIT */
#include <openrredline/redline.h>
#include "../src/verite/fifo.h"

#define F(value) ((value) * 65536L)

enum { WIDTH = 32, HEIGHT = 24, SIDE = 8, ALPHA_WIDTH = 16 };

static union {
    v_u32 alignment;
    v_u16 pixels[HEIGHT][WIDTH];
} frame;

static union {
    v_u32 alignment;
    v_u16 pixels[SIDE][SIDE];
    v_u16 packed[SIDE * SIDE];
} texels;

static int
covered(unsigned x, unsigned y)
{
    return x >= 4 && y >= 4 && (2 * x - 7) * 2 + (2 * y - 7) * 3 < 96;
}

static int
upload_texture(v_cmdbuffer *commands, v_surface *texture)
{
    v_u32 *words = V_AddToCmdList(commands, 3 + SIDE * SIDE / 2);
    unsigned i;

    if (!words)
        return 0;
    words[0] = RR_FIFO_MEM_WRITE;
    words[1] = V_GetBufferAddress(texture->buffer_group, 0);
    words[2] = SIDE * SIDE * 2;
    for (i = 0; i < SIDE * SIDE / 2; ++i)
        words[3 + i] = ((v_u32) texels.packed[2 * i] << 16) | texels.packed[2 * i + 1];
    return 1;
}

static int
save_frame(void)
{
    char path[MAX_PATH];
    DWORD length = GetEnvironmentVariableA("OPENVERITE_BOARD_FRAME", path, sizeof(path));
    DWORD written;
    HANDLE file;
    int ok;

    if (!length)
        return 1;
    if (length >= sizeof(path))
        return 0;
    file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    ok = WriteFile(file, frame.pixels, sizeof(frame.pixels), &written, NULL)
        && written == sizeof(frame.pixels);
    CloseHandle(file);
    return ok;
}

static int
check_lookup(v_handle handle, v_cmdbuffer *commands, v_surface *target)
{
    v_surface *table;
    union {
        v_u32 alignment;
        v_u16 pixels[256];
    } palette;
    union {
        v_u32 alignment;
        unsigned char bytes[8];
    } indexed = { 0 };
    unsigned i;

    for (i = 0; i < 256; ++i)
        palette.pixels[i] = (v_u16) (0x801f ^ (i << 5));
    for (i = 0; i < 7; ++i)
        indexed.bytes[i] = (unsigned char) (i * 43);
    if (VL_CreateSurface(handle, &table, 0, 1, V_PIXFMT_565, 16, 16) != VL_SUCCESS
        || VL_ContextInit(commands) != VL_SUCCESS
        || VL_InstallDstBuffer(commands, target) != VL_SUCCESS
        || VL_LoadBuffer(commands, table, 0, 32, 16, 16, NULL, &palette.alignment) != VL_SUCCESS
        || VL_InstallTextureMap(commands, table) != VL_SUCCESS
        || VL_SetTranspReject(commands, 1) != VL_SUCCESS
        || VL_SetAlphaThreshold(commands, 128) != VL_SUCCESS
        || VL_Lookup(commands, 3, 5, 7, 1, NULL, &indexed.alignment) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, *commands) != V_SUCCESS
        || V_ReadBuffer(handle, target->buffer_group, 0, 3, 5, 7, 1, 14, &frame.alignment) != V_SUCCESS)
        return 0;
    for (i = 0; i < 7; ++i)
        if (frame.pixels[0][i] != palette.pixels[indexed.bytes[i]])
            return 0;
    return 1;
}

static int
check_qspan(v_handle handle, v_cmdbuffer *commands, v_surface *target)
{
    v_u32 packet[] = { RR_FIFO_QSPAN, 16384, 0, 0, 0, (2u << 16) | 2u,
                       8, 12288, 0, 0x01000000UL, 0, 0x80000000UL };
    v_surface *texture;
    v_u32 *words;
    unsigned i;

    for (i = 0; i < SIDE * (SIDE - 1); ++i)
        texels.packed[i] = i % SIDE < SIDE / 2 ? 0xf800 : 0x07e0;
    if (VL_CreateSurface(handle, &texture, 0, 1, V_PIXFMT_565, SIDE, SIDE - 1) != VL_SUCCESS
        || VL_ContextInit(commands) != VL_SUCCESS
        || VL_InstallDstBuffer(commands, target) != VL_SUCCESS
        || VL_LoadBuffer(commands, texture, 0, SIDE * 2, SIDE, SIDE - 1, NULL, &texels.alignment) != VL_SUCCESS
        || VL_InstallTextureMapBasic(commands, texture) != VL_SUCCESS
        || VL_SetVClamp(commands, 1) != VL_SUCCESS
        || VL_SetSOffset(commands, 0xffff8000UL) != VL_SUCCESS
        || VL_SetSrcColorNoPad(commands, 1) != VL_SUCCESS
        || VL_SetDitherEnable(commands, 1) != VL_SUCCESS
        || VL_SetSrcFunc(commands, V_SRCFUNC_REPLACE) != VL_SUCCESS)
        return 0;
    words = V_AddToCmdList(commands, sizeof(packet) / sizeof(packet[0]));
    if (!words)
        return 0;
    for (i = 0; i < sizeof(packet) / sizeof(packet[0]); ++i)
        words[i] = packet[i];
    if (V_IssueCmdBuffer(handle, *commands) != V_SUCCESS
        || V_ReadBuffer(handle, target->buffer_group, 0, 2, 2, 8, 1, 16, &frame.alignment) != V_SUCCESS)
        return 0;
    for (i = 0; i < 8; ++i)
        if (frame.pixels[0][i] != (i < 4 ? 0xf800 : 0x07e0))
            return 0;
    return 1;
}

static int
probe_board(void)
{
    v_handle handle;
    v_cmdbuffer commands;
    v_surface *target, *texture, *depth, *alpha;
    v_xyuv vertices[] = { { F(4), F(4), 0, 0 }, { F(28), F(4), F(1), 0 },
                         { F(4), F(20), 0, F(1) } };
    v_xyuvq perspective[] = { { F(4), F(4), 0, 0, 0x01000000u },
                              { F(28), F(4), F(1), 0, 0x00400000u },
                              { F(4), F(20), 0, F(1), 0x01000000u } };
    unsigned x, y;
    int result = 1;

    if ((!GetEnvironmentVariableA("OPENVERITE_RVUX_WORKER", NULL, 0)
         && !GetEnvironmentVariableA("OPENVERITE_PCI_DRIVER", NULL, 0))
        || !GetEnvironmentVariableA("OPENVERITE_FIRMWARE", NULL, 0)
        || VL_OpenVerite(NULL, &handle) != VL_SUCCESS)
        return result;

    commands = V_CreateCmdBuffer(handle, 0, 0);
    if (!commands || VL_CreateSurface(handle, &target, 0, 1, V_PIXFMT_565, WIDTH, HEIGHT) != VL_SUCCESS
        || VL_CreateSurface(handle, &texture, 0, 1, V_PIXFMT_565, SIDE, SIDE) != VL_SUCCESS
        || VL_CreateSurface(handle, &depth, V_SURFACE_Z_BUFFER, 1, V_PIXFMT_565, WIDTH, HEIGHT) != VL_SUCCESS)
        goto cleanup;
    result = 2;
    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < SIDE; ++x)
            texels.pixels[y][x] = x < SIDE / 2 ? 0xf800 : 0x07e0;
    if (VL_InstallDstBuffer(&commands, target) != VL_SUCCESS
        || VL_FillBuffer(&commands, target, 0, 0, 0, WIDTH, HEIGHT, 0x001f) != VL_SUCCESS
        || VL_FillBuffer(&commands, depth, 0, 0, 0, WIDTH, HEIGHT, 0xffff) != VL_SUCCESS
        || !upload_texture(&commands, texture)
        || VL_InstallTextureMap(&commands, texture) != VL_SUCCESS
        || VL_SetSrcFunc(&commands, V_SRCFUNC_REPLACE) != VL_SUCCESS
        || VL_InstallZBuffer(&commands, depth) != VL_SUCCESS
        || VL_SetZBufMode(&commands, V_ZBUFMODE_LT) != VL_SUCCESS
        || VL_SetZBufWrMode(&commands, 1) != VL_SUCCESS
        || VL_SetZ(&commands, 0x40000000UL) != VL_SUCCESS
        || VL_Triangle(&commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                       (v_u32 *) &vertices[2]) != VL_SUCCESS
        || VL_SetSrcFunc(&commands, V_SRCFUNC_NOTEXTURE) != VL_SUCCESS
        || VL_SetFGColorARGB(&commands, 0xffffffffUL) != VL_SUCCESS
        || VL_SetZ(&commands, 0x80000000UL) != VL_SUCCESS
        || VL_Triangle(&commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                       (v_u32 *) &vertices[2]) != VL_SUCCESS)
        goto cleanup;

    result = 3;
    if (V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        goto cleanup;
    result = 4;
    if (V_ReadBuffer(handle, target->buffer_group, 0, 0, 0, WIDTH, HEIGHT,
                     WIDTH * 2, &frame.alignment) != V_SUCCESS)
        goto cleanup;
    result = 5;
    for (y = 0; y < HEIGHT; ++y)
        for (x = 0; x < WIDTH; ++x)
            if (frame.pixels[y][x] != (covered(x, y) ? ((x < 16) ? 0xf800 : 0x07e0) : 0x001f))
                goto cleanup;
    result = 6;
    if (V_ReadBuffer(handle, depth->buffer_group, 0, 0, 0, WIDTH, HEIGHT,
                     WIDTH * 2, &frame.alignment) != V_SUCCESS)
        goto cleanup;
    for (y = 0; y < HEIGHT; ++y)
        for (x = 0; x < WIDTH; ++x)
            if (frame.pixels[y][x] != (covered(x, y) ? 0x4000 : 0xffff))
                goto cleanup;
    result = 8;
    if (VL_SetZBufMode(&commands, V_ZBUFMODE_ALWAYS) != VL_SUCCESS
        || VL_SetZBufWrMode(&commands, 0) != VL_SUCCESS
        || VL_SetSrcFunc(&commands, V_SRCFUNC_REPLACE) != VL_SUCCESS
        || VL_FillBuffer(&commands, target, 0, 0, 0, WIDTH, HEIGHT, 0x001f) != VL_SUCCESS
        || VL_Triangle(&commands, V_FIFO_XYUVQ, (v_u32 *) &perspective[0], (v_u32 *) &perspective[1],
                       (v_u32 *) &perspective[2]) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        goto cleanup;
    result = 9;
    if (V_ReadBuffer(handle, target->buffer_group, 0, 0, 0, WIDTH, HEIGHT, WIDTH * 2, &frame.alignment) != V_SUCCESS
        || frame.pixels[5][20] != 0xf800 || frame.pixels[5][25] != 0x07e0 || frame.pixels[0][0] != 0x001f)
        goto cleanup;
    result = 10;
    if (VL_CreateSurface(handle, &alpha, 0, 1, V_PIXFMT_565, ALPHA_WIDTH / 2, SIDE) != VL_SUCCESS)
        goto cleanup;
    alpha->width = ALPHA_WIDTH;
    alpha->pixel_fmt = V_PIXFMT_8A;
    for (y = 0; y < SIDE; ++y)
        for (x = 0; x < ALPHA_WIDTH / 2; ++x)
            texels.packed[y * (ALPHA_WIDTH / 2) + x] = x < ALPHA_WIDTH / 4 ? 0 : 0xffff;
    if (VL_FillBuffer(&commands, target, 0, 0, 0, WIDTH, HEIGHT, 0x001f) != VL_SUCCESS
        || VL_LoadBuffer(&commands, alpha, 0, ALPHA_WIDTH, ALPHA_WIDTH, SIDE, NULL, &texels.alignment) != VL_SUCCESS
        || VL_InstallTextureMapBasic(&commands, alpha) != VL_SUCCESS
        || VL_SetBlendSrcFunc(&commands, V_BLENDSRCALPHA) != VL_SUCCESS
        || VL_SetBlendDstFunc(&commands, V_BLENDSRCALPHAINV) != VL_SUCCESS
        || VL_SetBlendEnable(&commands, 1) != VL_SUCCESS
        || VL_Triangle(&commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                       (v_u32 *) &vertices[2]) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        goto cleanup;
    result = 11;
    if (V_ReadBuffer(handle, target->buffer_group, 0, 0, 0, WIDTH, HEIGHT, WIDTH * 2, &frame.alignment) != V_SUCCESS
        || frame.pixels[6][6] != 0x001f || frame.pixels[6][20] != 0xffff || frame.pixels[0][0] != 0x001f)
        goto cleanup;
    result = 12;
    if (!save_frame())
        goto cleanup;
    result = 13;
    if (VL_FillBuffer(&commands, target, 0, 0, 0, WIDTH, HEIGHT, 0x001f) != VL_SUCCESS
        || VL_SetBlendEnable(&commands, 0) != VL_SUCCESS
        || VL_SetTranspReject(&commands, 1) != VL_SUCCESS
        || VL_SetAlphaThreshold(&commands, 128) != VL_SUCCESS
        || VL_Triangle(&commands, V_FIFO_XYUV, (v_u32 *) &vertices[0], (v_u32 *) &vertices[1],
                       (v_u32 *) &vertices[2]) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, target->buffer_group, 0, 0, 0, WIDTH, HEIGHT, WIDTH * 2, &frame.alignment) != V_SUCCESS
        || frame.pixels[6][6] != 0x001f || frame.pixels[6][20] != 0xffff)
        goto cleanup;
    result = 14;
    if (!check_lookup(handle, &commands, target))
        goto cleanup;
    result = check_qspan(handle, &commands, target) ? 0 : 15;

cleanup:
    if (VL_CloseVerite(handle) != VL_SUCCESS && !result)
        result = 7;
    return result;
}

void WINAPI
openrredline_board_entry(void)
{
    static const char message[] = "OpenRRedline Verite textures, Z16, alpha, QSpan, lookup and VRAM readback passed.\r\n";
    DWORD written;
    int result = probe_board();

    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    ExitProcess((UINT) result);
}
