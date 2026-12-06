/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include <vlib/vlib.h>

#define FP(x) ((v_s32) (x) * 65536L)

static int
probe(v_verite *board)
{
    v_cmdbuffer *list = VL_CreateCmdBuffer(board, 4, 4096);
    v_surface *surface = VL_CreateSurface(board, V_SURFACE_FRONT_BUFFER | V_SURFACE_BACK_BUFFER,
                                          V_PIXFMT_565, 8, 8);
    v_surface *texture = VL_CreateSurface(board, V_SURFACE_FRONT_BUFFER, V_PIXFMT_4I_565, 2, 2);
    v_surface view;
    v_memory *staging = VL_AllocLockedMem(board, 8);
    v_u32 packed[1] = { 0x00002121ul };
    v_u32 grid[4] = { 0x8000, 0, 0, 0 };
    v_u32 composite[4] = { 0xffff00fful, 0xff00ff00ul, 0xff0000fful, 0xfffffffful };
    v_u32 particle[4] = { 0x00030004ul, 0x00040003ul, 0, 0xff00ff00ul };
    v_u32 qspan[11] = { 0, 0, 0, 0, 0x00030003ul, 4, 0, 0, 0x00800000ul, 0, 0x80000000ul };
    v_u32 sprite[5] = { 0x00020002ul, 0x001f0000ul, 0x00040004ul, 0x07e0f800ul, 0 };
    v_u16 palette[2] = { 0xf800, 0x07e0 };
    v_u32 pixels[32], *readback = pixels;
    const v_u16 *words = (const v_u16 *) pixels;
    v_xy p = { FP(4), FP(4) };
    v_xy scanline[2] = { { FP(1), FP(6) }, { FP(5), 0 } };
    v_u32 q0 = 0x3f800000ul, q1 = 0x3f000000ul, q2 = 0;
    FILE *statistics;

    if (!list || !surface || !texture || !staging || !surface->back_buf_addr)
        return 2;
    if (VL_VertexSize(V_FIFO_RGBAFXYZUVQ) != sizeof(v_rgbafxyzuvq)
        || VL_QOffset(V_FIFO_RGBAFXYZUVQ) != 40 || VL_QOffset(V_FIFO_KFXY) != -1)
        return 3;
    VL_QNormalize(&q0, &q1, &q2);
    if (q0 != 0x800000ul || q1 != 0x400000ul || q2 != 0)
        return 4;
    staging->v_addr[0] = 0xf81f001ful;
    if (VL_CreateCmdList(list, 4096) || VL_CreateDMAList(list, 4)
        || VL_ContextInit(list) || VL_InstallDstBuffer(list, surface)
        || VL_SetFGColorABGR(list, 0xff0000fful) || VL_Bitfill(list, 0, 0, 8, 8)
        || VL_SetFGColorARGB(list, 0xff00ff00ul)
        || VL_IntLine(list, 0, 1, 0, 4, 0)
        || VL_SetFGColorARGB(list, 0xff0000fful) || VL_Rectangle(list, V_FIFO_XY, FP(2), FP(2), (v_u32 *) &p)
        || VL_SetFGColorARGB(list, 0xfffffffful) || VL_Span(list, V_FIFO_XY, (v_u32 *) scanline)
        || VL_DMA_MemWrite(list, surface->back_buf_addr + 112, staging, V_PIXFMT_565, 2)
        || VL_BitfillPatOpaque(list, surface, V_SURFACE_BACK_BUFFER, 0x001f, 0xffe0,
                               5, 1, 1, 4, 0, 4, 7, 4, 1)
        || VL_IssueCmdBuffer(board, list))
        return 5;
    memset(pixels, 0, sizeof(pixels));
    if (VL_MemReadRect(board, &readback, 16, surface->back_buf_addr, 16, V_PIXFMT_565, 8, 8))
        return 6;
    if (words[0] != 0xf800 || words[1] != 0x07e0 || words[3] != 0x07e0 || words[4] != 0xf800
        || words[3 * 8 + 3] != 0x001f || words[4 * 8 + 4] != 0x001f || words[5 * 8 + 4] != 0xf800
        || words[6 * 8] != 0xf800 || words[6 * 8 + 1] != 0xffff || words[6 * 8 + 4] != 0xffff
        || words[6 * 8 + 5] != 0xf800 || words[7 * 8] != 0x001f || words[7 * 8 + 1] != 0xf81f
        || words[7 * 8 + 4] != 0x001f || words[7 * 8 + 5] != 0xffe0)
        return 7;

    VL_PointSurface(board, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565, 8, 8, &view, surface->back_buf_addr);
    if (!view.front_buf_addr || VL_DestroySurface(board, surface) != V_CMDBUFFER_INUSE)
        return 8;
    p.x = FP(4);
    p.y = FP(4);
    if (VL_InstallDstBuffer(list, &view) || VL_LoadTexturePalette(texture, 1, 2, palette)
        || VL_FIFO_LoadSurface(list, texture, V_SURFACE_FRONT_BUFFER, 1, 2, 2, packed)
        || VL_InstallTextureMap(list, texture) || VL_SetSrcFunc(list, V_SRCFUNC_REPLACE)
        || VL_Rectangle(list, V_FIFO_XY, FP(4), FP(4), (v_u32 *) &p)
        || VL_IssueCmdBufferAsync(board, list) || VL_QueryCmdBuffer(board, list) != V_CMDBUFFER_AVAIL
        || VL_ReadSurface(board, &view, V_SURFACE_FRONT_BUFFER, 0, 0, 8, 8, 16, &readback))
        return 9;
    if (words[2 * 8 + 2] != 0x07e0 || words[2 * 8 + 5] != 0xf800
        || words[5 * 8 + 2] != 0x07e0 || words[5 * 8 + 5] != 0xf800)
        return 10;
    if (VL_FIFO_Warp(list, 0, 1, 2, 1, 0, 0, grid) || VL_IssueCmdBuffer(board, list)
        || VL_ReadSurface(board, &view, V_SURFACE_FRONT_BUFFER, 0, 0, 8, 8, 16, &readback)
        || words[8] != 0xf800 || words[9] != 0x07e0)
        return 15;

    if (VL_SetSrcFunc(list, V_SRCFUNC_NOTEXTURE)
        || VL_SetFGColorARGB(list, 0xffff0000ul)
        || VL_FIFO_QSpan(list, 1, qspan)
        || VL_FIFO_Particles(list, 1, particle)
        || VL_FIFO_Composite_Rect(list, V_PIXFMT_8888, 0, 5, 2, 2, 0, 0, FP(1), FP(1), composite)
        || VL_FIFO_MemWriteSprite(list, view.front_buf_addr, V_PIXFMT_565, sizeof(sprite) - 4, sprite) != V_PARAM_ERROR
        || VL_FIFO_MemWriteSprite(list, view.front_buf_addr, V_PIXFMT_565, sizeof(sprite), sprite)
        || VL_IssueCmdBuffer(board, list)
        || VL_ReadSurface(board, &view, V_SURFACE_FRONT_BUFFER, 0, 0, 8, 8, 16, &readback))
        return 16;
    if (words[1] != 0x001f || words[4] != 0xf800 || words[5] != 0x07e0
        || words[3 * 8 + 3] != 0xf800 || words[3 * 8 + 6] != 0xf800
        || words[4 * 8 + 3] != 0x07e0 || words[6 * 8 + 6] != 0x07e0
        || words[5 * 8] != 0xf81f || words[5 * 8 + 1] != 0x07e0
        || words[6 * 8] != 0x001f || words[6 * 8 + 1] != 0xffff)
        return 17;

    statistics = tmpfile();
    if (!statistics)
        return 11;
    VL_StatInit();
    VL_StatNewTriangle();
    VL_StatNewFrame();
    VL_StatNewPoint();
    VL_StatPrint(statistics);
    if (ferror(statistics) || ftell(statistics) <= 0)
        return 12;
    fclose(statistics);

    if (VL_DestroySurface(board, &view) || VL_DestroySurface(board, surface)
        || VL_DestroySurface(board, texture) || VL_FreeLockedMem(board, staging) || VL_DestroyCmdBuffer(list))
        return 13;
    return 0;
}

int
main(void)
{
    v_verite board;
    int result;

    if (V_OpenVerite(&board, NULL) != V_OPEN_OK)
        return 1;
    result = probe(&board);
    if (V_CloseVerite(&board) && !result)
        result = 14;
    if (result) {
        printf("OpenSpeedy3D coverage probe failed at %d\n", result);
        return result;
    }
    puts("OpenSpeedy3D VLIB coverage pixels passed");
    return 0;
}
