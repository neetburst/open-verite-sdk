/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_REDLINE_H
#define OPENRREDLINE_REDLINE_H

#include <openrredline/verite.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int vl_error;
typedef int vl_routine;
typedef void (__cdecl *vl_error_handler)(v_handle handle, vl_routine routine, vl_error error, int detail);

enum {
    VL_R_OpenVerite = 200,
    VL_R_CloseVerite = 201,
    VL_R_MemWrite = 204,
    VL_R_MemWriteRect = 206,
    VL_R_MemFill = 208,
    VL_R_MemFillRect = 209,
    VL_R_SetDisplayBase = 210,
    VL_R_SetStereoDisplayBase = 211,
    VL_R_SetPalette = 212,
    VL_R_WaitForDisplaySwitch = 213,
    VL_R_Sync = 214,
    VL_R_SetTexturePalette = 226,
    VL_R_SwapDisplaySurface = 227,
    VL_R_FillBuffer = 229,
    VL_R_LoadBuffer = 230,
    VL_R_InstallDstBuffer = 235,
    VL_R_InstallTextureMap = 236,
    VL_R_InstallTextureMapBasic = 237,
    VL_R_InstallZBuffer = 238,
    VL_R_CopyBuffer = 240,
    VL_R_BitfillNoPat = 241,
    VL_R_BitfillPatTransparent = 242,
    VL_R_BitfillPatOpaque = 243,
    VL_R_ContextInit = 244,
    VL_R_SetSrcBase = 245,
    VL_R_SetSrcFmt = 246,
    VL_R_SetSrcFunc = 247,
    VL_R_SetSrcFilter = 248,
    VL_R_SetSrcColorNoPad = 249,
    VL_R_SetSwapUV = 250,
    VL_R_SetChromaKey = 251,
    VL_R_SetZScissorEnable = 252,
    VL_R_SetSrcBGR = 253,
    VL_R_SetUClamp = 254,
    VL_R_SetVClamp = 255,
    VL_R_SetUMask = 256,
    VL_R_SetVMask = 257,
    VL_R_SetUMultiplier = 258,
    VL_R_SetVMultiplier = 259,
    VL_R_SetSOffset = 260,
    VL_R_SetTOffset = 261,
    VL_R_SetSrcStride = 262,
    VL_R_SetDstStride = 263,
    VL_R_SetZStride = 264,
    VL_R_SetDstBase = 265,
    VL_R_SetALUMode = 266,
    VL_R_SetBlendSrcFunc = 267,
    VL_R_SetBlendDstFunc = 268,
    VL_R_SetZBufMode = 269,
    VL_R_SetZBufWrMode = 270,
    VL_R_SetYUV2RGB = 271,
    VL_R_SetBlendEnable = 272,
    VL_R_SetDitherEnable = 273,
    VL_R_SetFogEnable = 274,
    VL_R_SetDstRdDisable = 275,
    VL_R_SetDstBGR = 276,
    VL_R_SetTranspReject = 277,
    VL_R_SetAlphaThreshold = 278,
    VL_R_SetDstFmt = 279,
    VL_R_SetPMask = 280,
    VL_R_SetPat = 281,
    VL_R_SetPatLength = 282,
    VL_R_SetPatEnable = 283,
    VL_R_SetPatOpaque = 284,
    VL_R_SetPatOffset = 285,
    VL_R_SetScissorX = 286,
    VL_R_SetScissorY = 287,
    VL_R_SetZBase = 288,
    VL_R_SetDitherOffset = 289,
    VL_R_SetFGColorABGR = 290,
    VL_R_SetFGColorARGB = 291,
    VL_R_SetBGColorABGR = 292,
    VL_R_SetBGColorARGB = 293,
    VL_R_SetFogColorBGR = 294,
    VL_R_SetFogColorRGB = 295,
    VL_R_SetDstColorABGR = 296,
    VL_R_SetDstColorARGB = 297,
    VL_R_SetChromaColor = 298,
    VL_R_SetChromaMask = 299,
    VL_R_SetCurrentTexture = 300,
    VL_R_SetZ = 301,
    VL_R_SetR = 302,
    VL_R_SetG = 303,
    VL_R_SetB = 304,
    VL_R_SetA = 305,
    VL_R_SetF = 306,
    VL_R_SetU = 307,
    VL_R_SetV = 308,
    VL_R_VertexSize = 309,
    VL_R_QOffset = 310,
    VL_R_QNormalize = 311,
    VL_R_Dot = 312,
    VL_R_Line = 313,
    VL_R_Polyline = 314,
    VL_R_IntLine = 315,
    VL_R_IntPolyline = 316,
    VL_R_AALine = 317,
    VL_R_AAEdge = 318,
    VL_R_Span = 319,
    VL_R_Square = 320,
    VL_R_Rectangle = 321,
    VL_R_Triangle = 322,
    VL_R_TriangleNormQ = 323,
    VL_R_Tristrip = 324,
    VL_R_Trifan = 325,
    VL_R_TriangleFill = 326,
    VL_R_Affine = 327,
    VL_R_Warp = 328,
    VL_R_Bitblt = 330,
    VL_R_CompositeRect = 331,
    VL_R_Bitfill = 333,
    VL_R_BitbltMem = 334,
    VL_R_Lookup = 336,
    VL_R_MemWriteSprite = 338,
    VL_R_Particles = 340,
    VL_R_QSpan = 342,
    VL_R_FrameMarker = 344,
    VL_R_RegisterErrorHandler = 345,
    VL_R_GetFunctionName = 346,
    VL_R_GetErrorText = 347,
    VL_R_GetLastError = 348,
    VL_R_GetExtensions = 349,
    VL_R_GetErrorHandler = 350,
    VL_R_CreateSurface = 351,
    VL_R_DestroySurface = 352,
    VL_R_SetSurfaceChromaKey = 353,
    VL_R_SetSurfaceChromaColor = 354,
    VL_R_SetSurfaceChromaMask = 355,
    VL_R_SetSurfaceColorPad = 356,
    VL_R_SetSurfaceBGR = 357,
    VL_R_SetSurfaceClamp = 358,
    VL_R_SetSurfaceTexturePalette = 359,
    VL_R_PointSurface = 360,
    VL_R_RestoreSurface = 361,
};

#define V_FIFO_XY      1
#define V_FIFO_XYUV    2
#define V_FIFO_XYUVQ   3
#define V_FIFO_IXYUVQ  4
#define V_FIFO_FXYUVQ  5
#define V_FIFO_XYZUVQ  6
#define V_FIFO_RGBFXY  7
#define V_FIFO_RGBXYZ  8
#define V_FIFO_IFXYUVQ 9
#define V_FIFO_IXYZUVQ 10
#define V_FIFO_RGBAFXYUVQ 11
#define V_FIFO_RGBAXYZUVQ 12
#define V_FIFO_XYZ    16
#define V_FIFO_KFXY   17
#define V_FIFO_KXYZ   18
#define V_FIFO_KAFXYUVQ 19
#define V_FIFO_KAXYZUVQ 20
#define V_FIFO_IXYZUV 21
#define V_FIFO_RGBAFXYZUVQ 22
#define V_FIFO_KAFXYZUVQ 24
#define V_FIFO_KXYUVQ 25
#define V_FIFO_IFXYZUVQ 26
#define V_FIFO_AXY    27
#define V_FIFO_KXY    28

typedef struct {
    v_s32 x, y;
} v_xy;

typedef struct {
    v_s32 x, y, u, v;
} v_xyuv;

typedef struct {
    v_s32 x, y, u, v;
    v_u32 q;
} v_xyuvq;

typedef struct {
    v_s32 x, y;
    v_u32 z;
    v_s32 u, v;
    v_u32 q;
} v_xyzuvq;

typedef struct {
    v_u32 rgb;
    v_s32 f, x, y;
} v_kfxy;

typedef struct {
    v_u32 rgb;
    v_s32 x, y;
    v_u32 z;
} v_kxyz;

typedef struct {
    v_u32 rgb;
    v_s32 a, x, y;
    v_u32 z;
    v_s32 u, v;
    v_u32 q;
} v_kaxyzuvq;

typedef struct {
    v_u32 rgb, x, y;
} v_kxy;

typedef struct { v_s32 i, x, y, u, v; v_u32 q; } v_ixyuvq;
typedef struct { v_s32 f, x, y, u, v; v_u32 q; } v_fxyuvq;
typedef struct { v_s32 x, y; v_u32 z; } v_xyz;
typedef struct { v_s32 r, g, b, f, x, y; } v_rgbfxy;
typedef struct { v_s32 r, g, b, x, y; v_u32 z; } v_rgbxyz;
typedef struct { v_s32 i, f, x, y, u, v; v_u32 q; } v_ifxyuvq;
typedef struct { v_s32 i, x, y; v_u32 z; v_s32 u, v; v_u32 q; } v_ixyzuvq;
typedef struct { v_s32 r, g, b, a, f, x, y, u, v; v_u32 q; } v_rgbafxyuvq;
typedef struct { v_s32 r, g, b, a, x, y; v_u32 z; v_s32 u, v; v_u32 q; } v_rgbaxyzuvq;
typedef struct { v_u32 rgb; v_s32 a, f, x, y, u, v; v_u32 q; } v_kafxyuvq;
typedef struct { v_s32 i, x, y; v_u32 z; v_s32 u, v; } v_ixyzuv;
typedef struct { v_s32 r, g, b, a, f, x, y; v_u32 z; v_s32 u, v; v_u32 q; } v_rgbafxyzuvq;
typedef struct { v_u32 rgb; v_s32 a, f, x, y; v_u32 z; v_s32 u, v; v_u32 q; } v_kafxyzuvq;
typedef struct { v_u32 rgb; v_s32 x, y, u, v; v_u32 q; } v_kxyuvq;
typedef struct { v_s32 i, f, x, y; v_u32 z; v_s32 u, v; v_u32 q; } v_ifxyzuvq;
typedef struct { v_u32 a, x, y; } v_axy;

/* Public x86 surface layout used by RRedline clients. */
typedef struct _v_surface {
    v_u32 width, height, pixel_fmt;
    v_u32 chroma_color, chroma_mask, chromakey;
    v_u32 color_pad, bgr, clamp;
    v_u32 *palette;
    v_u32 start_index, num_entries;
    v_u32 memsize, num_buffers, buffer_mask;
    v_buffer_group buffer_group;
} v_surface;

#define VL_SUCCESS                  600
#define VL_PARAM_ERROR              601
#define VL_ALLOC_FAILED             602
#define VL_BAD_PIXFMT               603
#define VL_ADDTOCMDLIST_FAILED      624
#define VL_FULLSCREEN_MODE_ONLY     625
#define VL_REQUIRES_BACK_BUFFER      627
#define VL_CANNOT_GET_HANDLE        632
#define VL_NO_ERROR                 629
#define VL_OPEN_FAILED              630
#define VL_FAILED                   634
#define V_SURFACE_UCLAMP 1
#define V_SURFACE_VCLAMP 2
#define V_FIFO_PACK_XY(x, y) ((((v_u32) (x) & 0xffffu) << 16) | ((v_u32) (y) & 0xffffu))
#define V_FIFO_LAST_PIXEL_DRAW 1
#define V_FIFO_LAST_PIXEL_OMIT 0

enum {
    V_SRCFUNC_NOTEXTURE = 0,
    V_SRCFUNC_REPLACE = 1,
    V_SRCFUNC_DECAL = 2,
    V_SRCFUNC_MODULATE = 3
};

typedef enum {
    V_BLENDSRCCOLOR = 0,
    V_BLENDSRCCOLORINV = 1,
    V_BLENDSRCALPHA = 2,
    V_BLENDSRCALPHAINV = 3,
    V_BLENDDSTALPHA = 4,
    V_BLENDDSTALPHAINV = 5,
    V_BLEND0 = 6,
    V_BLEND1 = 7,
    V_BLENDSRCALPHASAT = 8,
    V_BLENDSRCALPHASATINV = 9
} v_BlendFunc;

#define V_BLENDDSTCOLOR V_BLENDSRCCOLOR
#define V_BLENDDSTCOLORINV V_BLENDSRCCOLORINV

typedef enum {
    V_BLEND_DISABLE = 0,
    V_BLEND_ENABLE = 1
} v_BlendEnable;

enum {
    V_SRCFILTER_POINT = 0,
    V_SRCFILTER_BILINEAR = 1
};

typedef enum {
    V_ALUMODE_ZERO, V_ALUMODE_SRC_NOR_DST, V_ALUMODE_NOT_SRC_AND_DST, V_ALUMODE_NOT_SRC,
    V_ALUMODE_SRC_AND_NOT_DST, V_ALUMODE_NOT_DST, V_ALUMODE_SRC_XOR_DST, V_ALUMODE_SRC_NAND_DST,
    V_ALUMODE_SRC_AND_DST, V_ALUMODE_SRC_XNOR_DST, V_ALUMODE_DST, V_ALUMODE_NOT_SRC_OR_DST,
    V_ALUMODE_SRC, V_ALUMODE_SRC_OR_NOT_DST, V_ALUMODE_SRC_OR_DST, V_ALUMODE_ONE
} v_AluMode;

typedef enum { V_CHROMAKEY_DISABLE, V_CHROMAKEY_ENABLE } v_ChromaKey;
typedef enum { V_FOG_DISABLE, V_FOG_ENABLE } v_FogEnable;
typedef enum { V_DITHER_DISABLE, V_DITHER_ENABLE } v_DitherEnable;

#define V_SCISSORX(left, right) ((((v_u32) (left) & 0xffffu) << 16) | ((v_u32) (right) & 0xffffu))
#define V_SCISSORY(top, bottom) V_SCISSORX(top, bottom)
#define V_DITHEROFFSET(x, y) ((((v_u32) (y) & 3u) << 4) | ((v_u32) (x) & 3u))

typedef enum {
    V_ZBUFMODE_ALWAYS = 0,
    V_ZBUFMODE_LT     = 1,
    V_ZBUFMODE_EQ     = 2,
    V_ZBUFMODE_LE     = 3,
    V_ZBUFMODE_GT     = 4,
    V_ZBUFMODE_NE     = 5,
    V_ZBUFMODE_GE     = 6
} v_ZBufMode;

typedef enum {
    V_ZBUFWRMODE_DISABLE = 0,
    V_ZBUFWRMODE_ENABLE  = 1
} v_ZBufWrMode;

vl_error __cdecl VL_OpenVerite(HWND window, v_handle *handle);
vl_error __cdecl VL_CloseVerite(v_handle handle);
vl_error __cdecl VL_CreateSurface(v_handle handle, v_surface **surface,
                                 v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height);
vl_error __cdecl VL_DestroySurface(v_handle handle, v_surface *surface);
vl_error __cdecl VL_PointSurface(v_handle handle, v_surface **surface, v_u32 mask, v_u32 count,
                                v_u32 format, v_u32 width, v_u32 height, v_foreignAddress address);
vl_error __cdecl VL_RestoreSurface(v_handle handle, v_surface *surface);
vl_error __cdecl VL_SwapDisplaySurface(v_cmdbuffer *buffer, v_surface *surface);
vl_error __cdecl VL_SetDisplayBase(v_cmdbuffer *buffer, v_foreignAddress address);
vl_error __cdecl VL_SetStereoDisplayBase(v_cmdbuffer *buffer, v_foreignAddress even_address,
                                        v_foreignAddress odd_address);
vl_error __cdecl VL_WaitForDisplaySwitch(v_cmdbuffer *buffer);
vl_error __cdecl VL_FrameMarker(v_cmdbuffer *buffer, int frame_number);

vl_error __cdecl VL_ContextInit(v_cmdbuffer *buffer);
vl_error __cdecl VL_InstallDstBuffer(v_cmdbuffer *buffer, v_surface *surface);
vl_error __cdecl VL_LoadBuffer(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
                               v_u32 data_linebytes, v_u32 data_width, v_u32 data_height,
                               v_memory data_memory, v_u32 *data_addr);
vl_error __cdecl VL_MemWrite(v_cmdbuffer *buffer, v_foreignAddress address, v_memory memory, v_u32 *data,
                            v_u32 format, v_u32 width);
vl_error __cdecl VL_MemWriteRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 destination_pitch,
                                v_memory memory, v_u32 *data, v_u32 format, v_u32 source_pitch,
                                v_u32 width, v_u32 height);
vl_error __cdecl VL_MemFill(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pixel, v_u32 format, v_u32 width);
vl_error __cdecl VL_MemFillRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pitch, v_u32 pixel,
                               v_u32 format, v_u32 width, v_u32 height);
vl_error __cdecl VL_MemWriteSprite(v_cmdbuffer *buffer, v_u32 address, v_u32 format, v_u32 bytes,
                                  v_memory compressed_data);
vl_error __cdecl VL_SetSurfaceClamp(v_surface *surface, v_u32 uclamp, v_u32 vclamp);
vl_error __cdecl VL_SetSurfaceChromaKey(v_surface *surface, v_u32 value);
vl_error __cdecl VL_SetSurfaceChromaColor(v_surface *surface, v_u32 value);
vl_error __cdecl VL_SetSurfaceChromaMask(v_surface *surface, v_u32 value);
vl_error __cdecl VL_SetSurfaceBGR(v_surface *surface, v_u32 enable);
vl_error __cdecl VL_SetSurfaceColorPad(v_surface *surface, v_u32 enable);
vl_error __cdecl VL_SetSurfaceTexturePalette(v_surface *surface, int start, int count, v_u32 *colors);
vl_error __cdecl VL_SetTexturePalette(v_cmdbuffer *buffer, v_u32 start, v_u32 count, v_u32 *colors, v_u32 format);
vl_error __cdecl VL_SetPalette(v_cmdbuffer *buffer, v_u16 start, v_u16 count, v_u32 *colors);
vl_error __cdecl VL_InstallTextureMap(v_cmdbuffer *buffer, v_surface *surface);
vl_error __cdecl VL_InstallTextureMapBasic(v_cmdbuffer *buffer, v_surface *surface);
vl_error __cdecl VL_InstallZBuffer(v_cmdbuffer *buffer, v_surface *surface);
vl_error __cdecl VL_FillBuffer(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
                               v_u32 x, v_u32 y, v_u32 width, v_u32 height, v_u32 value);
vl_error __cdecl VL_CopyBuffer(v_cmdbuffer *buffer, v_surface *surface, v_u32 index, v_u32 alu_mode,
                               v_u16 dst_x, v_u16 dst_y, v_u16 width, v_u16 height,
                               v_u16 src_x, v_u16 src_y);
vl_error __cdecl VL_SetFGColorARGB(v_cmdbuffer *buffer, v_u32 argb);
vl_error __cdecl VL_SetFGColorABGR(v_cmdbuffer *buffer, v_u32 abgr);
vl_error __cdecl VL_SetBGColorARGB(v_cmdbuffer *buffer, v_u32 argb);
vl_error __cdecl VL_SetBGColorABGR(v_cmdbuffer *buffer, v_u32 abgr);
vl_error __cdecl VL_SetDstColorARGB(v_cmdbuffer *buffer, v_u32 argb);
vl_error __cdecl VL_SetDstColorABGR(v_cmdbuffer *buffer, v_u32 abgr);
vl_error __cdecl VL_SetR(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetG(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetB(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetA(v_cmdbuffer *buffer, v_u32 a);
vl_error __cdecl VL_SetBlendEnable(v_cmdbuffer *buffer, v_u32 blend_enable);
vl_error __cdecl VL_SetBlendSrcFunc(v_cmdbuffer *buffer, v_u32 blend_src_func);
vl_error __cdecl VL_SetBlendDstFunc(v_cmdbuffer *buffer, v_u32 blend_dst_func);
vl_error __cdecl VL_SetSrcFunc(v_cmdbuffer *buffer, v_u32 src_func);
vl_error __cdecl VL_SetSrcFilter(v_cmdbuffer *buffer, v_u32 src_filter);
vl_error __cdecl VL_SetScissorX(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetScissorY(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetChromaKey(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetChromaColor(v_cmdbuffer *buffer, v_u32 color, v_u32 format);
vl_error __cdecl VL_SetChromaMask(v_cmdbuffer *buffer, v_u32 mask, v_u32 format);
vl_error __cdecl VL_SetFogEnable(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetFogColorRGB(v_cmdbuffer *buffer, v_u32 color);
vl_error __cdecl VL_SetFogColorBGR(v_cmdbuffer *buffer, v_u32 color);
vl_error __cdecl VL_SetF(v_cmdbuffer *buffer, v_u32 f);
vl_error __cdecl VL_SetDitherEnable(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetDitherOffset(v_cmdbuffer *buffer, v_u32 offset);
vl_error __cdecl VL_SetTranspReject(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetAlphaThreshold(v_cmdbuffer *buffer, v_u8 threshold);
vl_error __cdecl VL_SetZBufMode(v_cmdbuffer *buffer, v_u32 mode);
vl_error __cdecl VL_SetZBufWrMode(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetZ(v_cmdbuffer *buffer, v_u32 z);
vl_error __cdecl VL_SetALUMode(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetPMask(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetPat(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetPatLength(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetPatOffset(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetPatOpaque(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetPatEnable(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetDstRdDisable(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetDstBGR(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetSrcBGR(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetSrcColorNoPad(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetSwapUV(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetYUV2RGB(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetUClamp(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetVClamp(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetU(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetV(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetSOffset(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetTOffset(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetUMask(v_cmdbuffer *buffer, v_u32 mask);
vl_error __cdecl VL_SetVMask(v_cmdbuffer *buffer, v_u32 mask);
vl_error __cdecl VL_SetUMultiplier(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetVMultiplier(v_cmdbuffer *buffer, v_u32 value);
vl_error __cdecl VL_SetZScissorEnable(v_cmdbuffer *buffer, v_u32 enable);
vl_error __cdecl VL_SetSrcBase(v_cmdbuffer *buffer, v_u32 address);
vl_error __cdecl VL_SetDstBase(v_cmdbuffer *buffer, v_u32 address);
vl_error __cdecl VL_SetZBase(v_cmdbuffer *buffer, v_u32 address);
vl_error __cdecl VL_SetSrcStride(v_cmdbuffer *buffer, v_u32 stride);
vl_error __cdecl VL_SetDstStride(v_cmdbuffer *buffer, v_u32 stride);
vl_error __cdecl VL_SetZStride(v_cmdbuffer *buffer, v_u32 stride);
vl_error __cdecl VL_SetSrcFmt(v_cmdbuffer *buffer, v_u32 format);
vl_error __cdecl VL_SetDstFmt(v_cmdbuffer *buffer, v_u32 format);
vl_error __cdecl VL_SetCurrentTexture(v_cmdbuffer *buffer, v_u32 address, v_u32 stride,
                                     v_u16 vmask, v_u16 umask, v_u32 umult, v_u32 vmult);
vl_error __cdecl VL_Bitblt(v_cmdbuffer *buffer, v_u16 dst_x, v_u16 dst_y, v_u16 width, v_u16 height,
                          v_u16 src_x, v_u16 src_y);
vl_error __cdecl VL_Bitfill(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height);
vl_error __cdecl VL_BitfillNoPat(v_cmdbuffer *buffer, v_surface *surface, v_u32 index, v_u32 foreground,
                               v_u16 x, v_u16 y, v_u16 width, v_u16 height);
vl_error __cdecl VL_BitfillPatTransparent(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
                                         v_u32 foreground, v_u32 pattern, v_u32 length, v_u32 offset,
                                         v_u16 x, v_u16 y, v_u16 width, v_u16 height);
vl_error __cdecl VL_BitfillPatOpaque(v_cmdbuffer *buffer, v_surface *surface, v_u32 index,
                                    v_u32 foreground, v_u32 background, v_u32 pattern, v_u32 length,
                                    v_u32 offset, v_u16 x, v_u16 y, v_u16 width, v_u16 height);
v_u32 __cdecl VL_VertexSize(v_u32 v_type);
vl_error __cdecl VL_QOffset(v_u32 v_type);
void __cdecl VL_QNormalize(v_u32 *q0, v_u32 *q1, v_u32 *q2);
vl_error __cdecl VL_Dot(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *vertex);
vl_error __cdecl VL_Line(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *first, v_u32 *last);
vl_error __cdecl VL_AALine(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *first, v_u32 *last);
vl_error __cdecl VL_AAEdge(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *first, v_u32 *last);
vl_error __cdecl VL_Polyline(v_cmdbuffer *buffer, v_u32 v_type, v_u32 count, v_u32 *vertices);
vl_error __cdecl VL_IntLine(v_cmdbuffer *buffer, v_u32 inclusive, v_u16 x0, v_u16 y0, v_u16 x1, v_u16 y1);
vl_error __cdecl VL_IntPolyline(v_cmdbuffer *buffer, v_u32 inclusive, v_u32 count, v_u32 *vertices);
vl_error __cdecl VL_Rectangle(v_cmdbuffer *buffer, v_u32 v_type, v_u32 width, v_u32 height, v_u32 *vertex);
vl_error __cdecl VL_Square(v_cmdbuffer *buffer, v_u32 v_type, v_u32 side, v_u32 *vertex);
vl_error __cdecl VL_Span(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *start, v_u32 *delta);
vl_error __cdecl VL_Affine(v_cmdbuffer *buffer, v_u32 x, v_u32 y, v_u32 u, v_u32 v,
                           v_u32 width, v_u32 height, v_u32 dudx, v_u32 dvdx, v_u32 dudy, v_u32 dvdy);
vl_error __cdecl VL_Warp(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                         v_u32 u, v_u32 v, v_memory texture_coordinates);
vl_error __cdecl VL_BitbltMem(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                             v_byte_swap pixel_format, v_memory memory, v_u32 *pixels);
vl_error __cdecl VL_Lookup(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                          v_memory memory, v_u32 *indices);
vl_error __cdecl VL_CompositeRect(v_cmdbuffer *buffer, v_u16 format, v_u16 x, v_u16 y,
                                 v_u16 width, v_u16 height, v_u32 u, v_u32 v,
                                 v_u32 u_end, v_u32 v_end, v_memory colors);
vl_error __cdecl VL_Particles(v_cmdbuffer *buffer, v_u32 count, v_memory data);
vl_error __cdecl VL_QSpan(v_cmdbuffer *buffer, v_u32 count, v_memory data);
vl_error __cdecl VL_Triangle(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *a, v_u32 *b, v_u32 *c);
vl_error __cdecl VL_TriangleNormQ(v_cmdbuffer *buffer, v_u32 v_type, v_u32 *a, v_u32 *b, v_u32 *c);
#define VL_Triangle3 VL_TriangleNormQ
vl_error __cdecl VL_Tristrip(v_cmdbuffer *buffer, v_u32 v_type, v_u32 tri_count, v_u32 *verts);
vl_error __cdecl VL_Trifan(v_cmdbuffer *buffer, v_u32 v_type, v_u32 vert_count, v_u32 *verts);
vl_error __cdecl VL_TriangleFill(v_cmdbuffer *buffer, v_u32 x0, v_u32 y0,
                                 v_u32 x1, v_u32 y1, v_u32 x2, v_u32 y2);
vl_error __cdecl VL_RegisterErrorHandler(vl_error_handler handler);
vl_error_handler __cdecl VL_GetErrorHandler(void);
vl_error __cdecl VL_GetLastError(vl_error *error, vl_routine *routine, int *detail);
vl_error __cdecl VL_GetErrorText(vl_error error, LPSTR text, int capacity);
vl_error __cdecl VL_GetFunctionName(vl_routine routine, LPSTR text, int capacity);
char *__cdecl VL_GetExtensions(v_handle handle);
void *__cdecl VL_GetExtensionFunction(char *name);

/* Returns the OpenRRedline build scaffold version. */
unsigned int __cdecl openrredline_redline_scaffold_version(void);

#ifdef __cplusplus
}
#endif

#endif
