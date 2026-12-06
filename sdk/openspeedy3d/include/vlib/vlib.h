/* SPDX-License-Identifier: MIT */
#ifndef OPENSPEEDY3D_VLIB_H
#define OPENSPEEDY3D_VLIB_H

#include <spd3d/spd3d.h>
#include <stdio.h>

#define V_SUCCESS 0
#define V_NOT_IMPLEMENTED 1
#define V_PARAM_ERROR 3
#define V_CMDLIST_OVERFLOW 4
#define V_ALLOC_ERROR 6
#define V_CMDBUFFER_INUSE 7
#define V_CMDBUFFER_AVAIL 8
#define V_LOCK_PAGES_FAILED 9

#define V_DEFAULT_CMDLIST_SIZE 4096
#define V_DEFAULT_DMALIST_SIZE 512
#define V_MAX_DMALIST_SIZE 2048
#define V_SURFACE_UCLAMP 1
#define V_SURFACE_VCLAMP 2

typedef v_u32 v_foreignAddress;

typedef enum {
    V_SURFACE_FRONT_BUFFER = 1,
    V_SURFACE_BACK_BUFFER = 2,
    V_SURFACE_Z_BUFFER = 4,
    V_SURFACE_BUFFER_SEQ = 8,
    V_SURFACE_BUFFER_INT = 16,
    V_SURFACE_ACE_BUFFER = 32
} v_buffer_mask;

/* The public descriptors have the 32-bit DOS sizes and field offsets. The
 * command and buffer addresses for native DMA are reserved in this backend. */
#pragma pack(push, 4)
typedef struct _v_cmdbuffer {
    v_verite *verite;
    struct _v_cmdbuffer *(*pfnCallBack)(v_verite *, struct _v_cmdbuffer *);
    v_memory *cmdMemObj, *dmaMemObj;
    v_u32 *cmdlist_ptr, *cmdlist_end_ptr;
    v_u32 cmdlist_phys_addr, curr_dmacmd_len, curr_cmd_phys_index, max_cmds_in_page;
    v_dmalist_entry *dmastart_ptr, *dmalist_ptr, *dmalist_end_ptr, *dmaend_ptr;
    v_u32 dmastart_phys_addr, dmaend_phys_addr;
    v_u32 *dmalink_ptr;
    v_u32 curr_dmalink_index, max_dmalist_entries, avail_dmalist_entries;
} v_cmdbuffer;

typedef struct {
    v_u32 buffer_mask, pixel_type, width, height, linebytes, z_linebytes;
    v_u32 chroma_color, chroma_mask, chromakey;
    v_u32 color_pad, bgr;
    v_u32 clamp, stride, z_stride;
    v_u16 *palette;
    v_u32 front_buf_addr, back_buf_addr, z_buf_addr;
} v_surface;
#pragma pack(pop)

#ifdef __cplusplus
extern "C" {
#endif

v_cmdbuffer *VL_CreateCmdBuffer(v_verite *verite, int dmalist_entries, int cmdlist_size);
void VL_ResetCmdBuffer(v_cmdbuffer *cmdbuffer);
int VL_IssueCmdBuffer(v_verite *verite, v_cmdbuffer *cmdbuffer);
int VL_IssueCmdBufferAsync(v_verite *verite, v_cmdbuffer *cmdbuffer);
int VL_QueryCmdBuffer(v_verite *verite, v_cmdbuffer *cmdbuffer);
int VL_DestroyCmdBuffer(v_cmdbuffer *cmdbuffer);
void VL_SetCmdBufferCallBack(v_cmdbuffer *cmdbuffer, void *callback);
void *VL_GetCmdBufferCallBack(v_cmdbuffer *cmdbuffer);

v_surface *VL_CreateSurface(v_verite *verite, v_u32 buffer_mask, v_u32 pixtype,
                            v_u32 width, v_u32 height);
void VL_PointSurface(v_verite *verite, v_u32 mask, v_u32 format, v_u32 width, v_u32 height,
                     v_surface *description, v_foreignAddress address);
int VL_DestroySurface(v_verite *verite, v_surface *surface);
int VL_InstallDstBuffer(v_cmdbuffer *cmdbuffer, v_surface *surface);
int VL_FIFO_LoadSurface(v_cmdbuffer *cmdbuffer, v_surface *surface, v_u32 buffer_mask,
                        v_u32 data_linebytes, v_u32 data_width, v_u32 data_height, v_u32 *data);
#define VL_LoadSurface VL_FIFO_LoadSurface
int VL_SetSurfaceClamp(v_surface *surface, v_u32 uclamp, v_u32 vclamp);
int VL_SetSurfaceChromaKey(v_surface *surface, v_u32 value);
int VL_SetSurfaceChromaColor(v_surface *surface, v_u32 value);
int VL_SetSurfaceChromaMask(v_surface *surface, v_u32 value);
int VL_InstallTextureMap(v_cmdbuffer *cmdbuffer, v_surface *texture_surf);
int VL_InstallTextureMapBasic(v_cmdbuffer *cmdbuffer, v_surface *texture_surf);
int VL_InstallZBuffer(v_cmdbuffer *cmdbuffer, v_surface *zbuffer_surf);
int VL_FillSurface(v_cmdbuffer *cmdbuffer, v_surface *surface, v_u32 buffer_mask,
                   v_u32 xorg, v_u32 yorg, v_u32 width, v_u32 height, v_u32 data);
int VL_CopySurface(v_cmdbuffer *cmdbuffer, v_surface *surface, v_u32 alu_mode, v_u32 buffer_mask,
                   v_u16 dst_x, v_u16 dst_y, v_u16 width, v_u16 height, v_u16 src_x, v_u16 src_y);
int VL_ReadSurface(v_verite *verite, v_surface *surface, v_u32 buffer_mask,
                   v_u32 xorg, v_u32 yorg, v_u32 width, v_u32 height,
                   v_u32 data_linebytes, v_u32 **data);

int VL_ContextInit(v_cmdbuffer *cmdbuffer);
int VL_SetFGColorARGB(v_cmdbuffer *cmdbuffer, v_u32 fg_color);
int VL_SetA(v_cmdbuffer *cmdbuffer, v_u32 a);
int VL_SetBlendEnable(v_cmdbuffer *cmdbuffer, v_u32 blend_enable);
int VL_SetBlendSrcFunc(v_cmdbuffer *cmdbuffer, v_u32 blend_src_func);
int VL_SetBlendDstFunc(v_cmdbuffer *cmdbuffer, v_u32 blend_dst_func);
int VL_SetSrcFunc(v_cmdbuffer *cmdbuffer, v_u32 src_func);
int VL_SetSrcFilter(v_cmdbuffer *cmdbuffer, v_u32 src_filter);
int VL_SetScissorX(v_cmdbuffer *cmdbuffer, v_u32 value);
int VL_SetScissorY(v_cmdbuffer *cmdbuffer, v_u32 value);
int VL_SetChromaKey(v_cmdbuffer *cmdbuffer, v_u32 enable);
int VL_SetChromaColor(v_cmdbuffer *cmdbuffer, v_u32 color, v_u32 format);
int VL_SetChromaMask(v_cmdbuffer *cmdbuffer, v_u32 mask, v_u32 format);
int VL_SetFogEnable(v_cmdbuffer *cmdbuffer, v_u32 enable);
int VL_SetFogColorRGB(v_cmdbuffer *cmdbuffer, v_u32 color);
int VL_SetFogColorBGR(v_cmdbuffer *cmdbuffer, v_u32 color);
int VL_SetF(v_cmdbuffer *cmdbuffer, v_u32 f);
int VL_SetDitherEnable(v_cmdbuffer *cmdbuffer, v_u32 enable);
int VL_SetDitherOffset(v_cmdbuffer *cmdbuffer, v_u32 offset);
int VL_SetTranspReject(v_cmdbuffer *cmdbuffer, v_u32 enable);
int VL_SetAlphaThreshold(v_cmdbuffer *cmdbuffer, v_u8 threshold);
int VL_SetZBufMode(v_cmdbuffer *cmdbuffer, v_u32 mode);
int VL_SetZBufWrMode(v_cmdbuffer *cmdbuffer, v_u32 enable);
int VL_SetZ(v_cmdbuffer *cmdbuffer, v_u32 z);
#define VL_SetZBufferMode VL_SetZBufMode
#define VL_SetZBufferWriteEnable VL_SetZBufWrMode
#define VL_SetSrcUMask VL_SetUMask
#define VL_SetSrcVMask VL_SetVMask
#define VL_SetPattern VL_SetPat
#define VL_SetPatternLength VL_SetPatLength
#define VL_SetPatternOffset VL_SetPatOffset
#define VL_SetPlanemask VL_SetPMask
#define VL_SetFGColor VL_SetFGColorABGR
#define VL_SetBGColor VL_SetBGColorABGR
#define VL_SetDstColor VL_SetDstColorABGR
#define VL_SetFogColor VL_SetFogColorBGR
#define VL_SetSrcWidth VL_SetUMultiplier
#define VL_SetSrcHeight VL_SetVMultiplier
#define VL_SetTexture(buffer, base, stride, vm, um, u, v) \
    VL_SetCurrentTexture((buffer), (base), (stride), (vm), (um), ((v_u32) (u) << 16), ((v_u32) (v) << 16))
#define VL_SetSurfaceSwapRB(surface, swap) VL_SetSurfaceBGR((surface), !(swap))
#define VL_SetSrcSwapRB(buffer, swap) VL_SetSrcBGR((buffer), !(swap))
#define VL_SetDstSwapRB(buffer, swap) VL_SetDstBGR((buffer), !(swap))
int VL_VertexSize(v_u32 v_type);
int VL_Triangle(v_cmdbuffer *cmdbuffer, v_u32 v_type, v_u32 *verts);
int VL_Tristrip(v_cmdbuffer *cmdbuffer, v_u32 v_type, v_u32 tri_count, v_u32 *verts);
int VL_Trifan(v_cmdbuffer *cmdbuffer, v_u32 v_type, v_u32 vert_count, v_u32 *verts);
/* Each coordinate carries a signed 16.16 value as an unsigned word. */
int VL_TriangleFill(v_cmdbuffer *cmdbuffer, v_u32 x0, v_u32 y0, v_u32 x1, v_u32 y1,
                    v_u32 x2, v_u32 y2);

int VL_CreateCmdList(v_cmdbuffer *buffer, int bytes);
int VL_CreateDMAList(v_cmdbuffer *buffer, int entries);
v_u32 *VL_AddToCmdList(v_cmdbuffer *buffer, v_u32 words);
v_u32 *VL_AddToCmdAndDMAList(v_cmdbuffer **buffer, v_u32 words, v_u32 descriptors);
void VL_PrepareNextDMACmd(v_cmdbuffer *buffer);
int VL_AddDMACmd(v_cmdbuffer *buffer, v_u32 port, v_memory *memory, v_u32 *address, v_u32 words);

v_memory *VL_AllocMemoryObject(v_verite *verite, v_u32 *address, v_u32 bytes);
v_memory *VL_AllocLockedMem(v_verite *verite, v_u32 bytes);
int VL_FreeLockedMem(v_verite *verite, v_memory *memory);
int VL_LockPages(v_verite *verite, v_memory *memory);
void VL_UnlockPages(v_verite *verite, v_memory *memory);
void VL_FreeMemoryObject(v_verite *verite, v_memory *memory);
v_u32 VL_GetDMAEntries(v_memory *memory, v_u32 *address, v_u32 words);

int VL_FIFO_MemWrite(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 *data, v_u32 format, v_u32 width);
int VL_DMA_MemWrite(v_cmdbuffer *buffer, v_foreignAddress address, v_memory *data, v_u32 format, v_u32 width);
int VL_FIFO_MemWriteRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 dest_pitch, v_u32 *data,
                        v_u32 format, v_u32 src_pitch, v_u32 width, v_u32 height);
int VL_DMA_MemWriteRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 dest_pitch, v_memory *data,
                       v_u32 format, v_u32 src_pitch, v_u32 width, v_u32 height);
int VL_DMA_LoadSurface(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask,
                      v_u32 pitch, v_u32 width, v_u32 height, v_memory *data);
int VL_MemFill(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 value, v_u32 format, v_u32 width);
int VL_MemFillRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pitch, v_u32 value,
                   v_u32 format, v_u32 width, v_u32 height);
int VL_MemRead(v_verite *verite, v_u32 **data, v_foreignAddress address, v_u32 format, v_u32 width);
int VL_MemReadRect(v_verite *verite, v_u32 **data, v_u32 dest_pitch, v_foreignAddress address,
                   v_u32 src_pitch, v_u32 format, v_u32 width, v_u32 height);
#define VL_MemWrite VL_FIFO_MemWrite
#define VL_MemWriteRect VL_FIFO_MemWriteRect

int VL_SetSrcColorNoPad(v_cmdbuffer *buffer, v_u32 value);
int VL_SetSwapUV(v_cmdbuffer *buffer, v_u32 value);
int VL_SetZScissorEnable(v_cmdbuffer *buffer, v_u32 value);
int VL_SetSrcBGR(v_cmdbuffer *buffer, v_u32 value);
int VL_SetUMask(v_cmdbuffer *buffer, v_u32 value);
int VL_SetVMask(v_cmdbuffer *buffer, v_u32 value);
int VL_SetUMultiplier(v_cmdbuffer *buffer, v_u32 value);
int VL_SetVMultiplier(v_cmdbuffer *buffer, v_u32 value);
int VL_SetSOffset(v_cmdbuffer *buffer, v_u32 value);
int VL_SetTOffset(v_cmdbuffer *buffer, v_u32 value);
int VL_SetALUMode(v_cmdbuffer *buffer, v_u32 value);
int VL_SetYUV2RGB(v_cmdbuffer *buffer, v_u32 value);
int VL_SetDstRdDisable(v_cmdbuffer *buffer, v_u32 value);
int VL_SetDstBGR(v_cmdbuffer *buffer, v_u32 value);
int VL_SetPMask(v_cmdbuffer *buffer, v_u32 value);
int VL_SetPat(v_cmdbuffer *buffer, v_u32 value);
int VL_SetPatLength(v_cmdbuffer *buffer, v_u32 value);
int VL_SetPatEnable(v_cmdbuffer *buffer, v_u32 value);
int VL_SetPatOpaque(v_cmdbuffer *buffer, v_u32 value);
int VL_SetPatOffset(v_cmdbuffer *buffer, v_u32 value);
int VL_SetBGColorARGB(v_cmdbuffer *buffer, v_u32 value);
int VL_SetDstColorARGB(v_cmdbuffer *buffer, v_u32 value);
int VL_SetU(v_cmdbuffer *buffer, v_u32 value);
int VL_SetV(v_cmdbuffer *buffer, v_u32 value);
int VL_SetBGColorABGR(v_cmdbuffer *buffer, v_u32 color);
int VL_SetDstColorABGR(v_cmdbuffer *buffer, v_u32 color);
int VL_SetUClamp(v_cmdbuffer *buffer, v_u32 value);
int VL_SetVClamp(v_cmdbuffer *buffer, v_u32 value);
int VL_SetDstBase(v_cmdbuffer *buffer, v_u32 address);
int VL_SetSrcBase(v_cmdbuffer *buffer, v_u32 address);
int VL_SetZBase(v_cmdbuffer *buffer, v_u32 address);
int VL_SetDstFmt(v_cmdbuffer *buffer, v_u32 format);
int VL_SetSrcFmt(v_cmdbuffer *buffer, v_u32 format);
int VL_SetDstStride(v_cmdbuffer *buffer, v_u32 stride);
int VL_SetSrcStride(v_cmdbuffer *buffer, v_u32 stride);
int VL_SetZStride(v_cmdbuffer *buffer, v_u32 stride);
int VL_SetCurrentTexture(v_cmdbuffer *buffer, v_u32 base, v_u32 stride, v_u16 vmask,
                         v_u16 umask, v_u32 umult, v_u32 vmult);
int VL_LoadTexturePalette(v_surface *surface, int start, int count, v_u16 *entries);
int VL_Load4BitTexturePalette(v_cmdbuffer *buffer, v_u16 *entries);
int VL_SetSurfaceColorPad(v_surface *surface, v_u32 value);
int VL_SetSurfaceBGR(v_surface *surface, v_u32 value);
int VL_DisplaySurface(v_cmdbuffer *buffer, v_surface *surface, v_u32 refresh_rate);
int VL_SwapDisplaySurface(v_cmdbuffer *buffer, v_surface *surface);
int VL_SetStereoDisplayBase(v_cmdbuffer *buffer, v_foreignAddress even, v_foreignAddress odd);
int VL_SetDisplayBase(v_cmdbuffer *buffer, v_foreignAddress address);
int VL_SetDisplay(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pitch, v_u32 format,
                  v_u32 rate, v_u32 width, v_u32 height);
int VL_SetPalette(v_cmdbuffer *buffer, v_u16 start, v_u16 count, v_u32 *colors);
int VL_WaitForDisplaySwitch(v_cmdbuffer *buffer);

int VL_Bitblt(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height, v_u16 sx, v_u16 sy);
int VL_Bitfill(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height);
int VL_BitfillNoPat(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask, v_u32 fg,
                    v_u16 x, v_u16 y, v_u16 width, v_u16 height);
int VL_BitfillPatTransparent(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask, v_u32 fg, v_u32 pat,
                             v_u32 enabled, v_u32 opaque, v_u32 length, v_u32 offset,
                             v_u16 x, v_u16 y, v_u16 width, v_u16 height);
int VL_BitfillPatOpaque(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask, v_u32 fg, v_u32 bg, v_u32 pat,
                        v_u32 enabled, v_u32 opaque, v_u32 length, v_u32 offset,
                        v_u16 x, v_u16 y, v_u16 width, v_u16 height);

int VL_QOffset(v_u32 type);
void VL_QNormalize(v_u32 *q0, v_u32 *q1, v_u32 *q2);
int VL_Triangle3(v_cmdbuffer *buffer, v_u32 type, v_u32 *a, v_u32 *b, v_u32 *c);
int VL_Dot(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertex);
int VL_Line(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertices);
int VL_Polyline(v_cmdbuffer *buffer, v_u32 type, v_u32 segments, v_u32 *vertices);
int VL_IntLine(v_cmdbuffer *buffer, v_u32 last, v_u16 x0, v_u16 y0, v_u16 x1, v_u16 y1);
int VL_IntPolyline(v_cmdbuffer *buffer, v_u32 last, v_u32 segments, v_u32 *vertices);
int VL_Span(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertices);
int VL_AALine(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertices);
int VL_AAEdge(v_cmdbuffer *buffer, v_u32 type, v_u32 *a, v_u32 *b);
int VL_Rectangle(v_cmdbuffer *buffer, v_u32 type, v_u32 width, v_u32 height, v_u32 *vertex);
int VL_Square(v_cmdbuffer *buffer, v_u32 type, v_u32 side, v_u32 *vertex);
int VL_FIFO_Warp(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                 v_u32 u, v_u32 v, v_u32 *coordinates);
int VL_DMA_Warp(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                v_u32 u, v_u32 v, v_memory *coordinates);
#define VL_Warp VL_FIFO_Warp

int VL_FIFO_Composite_Rect(v_cmdbuffer *buffer, v_u16 format, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                           v_u32 u_start, v_u32 v_start, v_u32 u_stop, v_u32 v_stop, v_u32 *pixels);
int VL_DMA_Composite_Rect(v_cmdbuffer *buffer, v_u16 format, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                          v_u32 u_start, v_u32 v_start, v_u32 u_stop, v_u32 v_stop, v_memory *pixels);
int VL_FIFO_MemWriteSprite(v_cmdbuffer *buffer, v_u32 address, v_u32 format, v_u32 bytes, v_u32 *stream);
int VL_DMA_MemWriteSprite(v_cmdbuffer *buffer, v_u32 address, v_u32 format, v_u32 bytes, v_memory *stream);
#define VL_MemWriteSprite VL_FIFO_MemWriteSprite

int VL_FIFO_Particles(v_cmdbuffer *buffer, v_u32 count, v_u32 *particles);
int VL_DMA_Particles(v_cmdbuffer *buffer, v_u32 count, v_memory *particles);
int VL_FIFO_QSpan(v_cmdbuffer *buffer, v_u32 count, v_u32 *spans);
int VL_DMA_QSpan(v_cmdbuffer *buffer, v_u32 count, v_memory *spans);
#define VL_Composite_Rect VL_FIFO_Composite_Rect
#define VL_Particles VL_FIFO_Particles

int VL_Affine(v_cmdbuffer *buffer, v_u32 x, v_u32 y, v_u32 u, v_u32 v,
              v_u32 width, v_u32 height, v_u32 dudx, v_u32 dvdx, v_u32 dudy, v_u32 dvdy);
int VL_Sync(v_cmdbuffer *buffer);
int VL_FrameMarker(v_cmdbuffer *buffer, int frame);
int VL_TimerResetAll(v_cmdbuffer *buffer);
int VL_TimerStart(v_cmdbuffer *buffer, int timer);
int VL_TimerStop(v_cmdbuffer *buffer, int timer);
float VL_TimerGet(v_cmdbuffer *buffer, int timer);
int VL_SetFGColorABGR(v_cmdbuffer *buffer, v_u32 color);
int VL_SetR(v_cmdbuffer *buffer, v_u32 value);
int VL_SetG(v_cmdbuffer *buffer, v_u32 value);
int VL_SetB(v_cmdbuffer *buffer, v_u32 value);

void VL_StatInit(void);
void VL_StatNewFrame(void);
void VL_StatNewPoint(void);
void VL_StatNewLineSeg(void);
void VL_StatNewTriangle(void);
void VL_StatNewPixel(void);
void VL_StatNewTexMem(v_u32 bytes);
void VL_StatPrint(FILE *file);

typedef struct {
    v_u32 *addr;
    v_u32 port : 2;
    v_u32 len : 22;
    v_u32 reserved : 7;
    v_u32 link : 1;
} v_env_dmalist_entry;

int VL_ParseSpd3dCmdsFIFO(v_env_dmalist_entry *descriptors, FILE *file);
int VL_ParseSpd3dCmdsDMA(v_u32 address, FILE *file);
void VL_PrintFIFOList(FILE *file, v_cmdbuffer *buffer);
void VL_PrintDMAList(FILE *file, v_cmdbuffer *buffer);

#ifdef __cplusplus
}
#endif

#endif
