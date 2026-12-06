/* SPDX-License-Identifier: MIT */
#ifndef OPENSPEEDY3D_SPD3D_H
#define OPENSPEEDY3D_SPD3D_H

typedef unsigned char v_u8;
typedef unsigned short v_u16;
typedef unsigned long v_u32;
typedef signed long v_s32;
typedef v_u32 v_physaddr;

#define V_FIFO_XY    1
#define V_FIFO_XYUV  2
#define V_FIFO_XYUVQ 3
#define V_FIFO_XYZUVQ 6
#define V_FIFO_KFXY 17
#define V_FIFO_KXYZ 18
#define V_FIFO_KAXYZUVQ 20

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
    v_s32 x, y, z, u, v;
    v_u32 q;
} v_xyzuvq;

typedef struct {
    v_u32 rgb;
    v_s32 f, x, y;
} v_kfxy;

typedef struct {
    v_u32 rgb;
    v_s32 x, y, z;
} v_kxyz;

typedef struct {
    v_u32 rgb;
    v_s32 a, x, y, z, u, v;
    v_u32 q;
} v_kaxyzuvq;

#include <spd3d/vertex.h>

typedef enum {
    V_PIXFMT_332 = 1,
    V_PIXFMT_8I = 2,
    V_PIXFMT_8A = 3,
    V_PIXFMT_565 = 4,
    V_PIXFMT_4444 = 5,
    V_PIXFMT_1555 = 6,
    V_PIXFMT_4I_565 = 8,
    V_PIXFMT_4I_4444 = 9,
    V_PIXFMT_4I_1555 = 10,
    V_PIXFMT_8888 = 12,
    V_PIXFMT_Y0CRY1CB = 13
} v_PixFmt;

#define V_PIXFMT_Y0CBY1CR V_PIXFMT_Y0CRY1CB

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
    V_ZBUFMODE_LT = 1,
    V_ZBUFMODE_EQ = 2,
    V_ZBUFMODE_LE = 3,
    V_ZBUFMODE_GT = 4,
    V_ZBUFMODE_NE = 5,
    V_ZBUFMODE_GE = 6
} v_ZBufMode;

typedef enum {
    V_ZBUFWRMODE_DISABLE = 0,
    V_ZBUFWRMODE_ENABLE = 1
} v_ZBufWrMode;

typedef enum {
    V_WORD_FIFO_PORT = 0,
    V_BYTE_FIFO_PORT = 1,
    V_OTHER_FIFO_PORT = 2,
    V_SHORT_FIFO_PORT = 3
} v_byte_swap;

#define V_DMALENGTH_BITS 0x00fffffcUL
#define V_FIFO_RESERVED0 0
#define V_FIFO_RESERVED1 1
#define V_FIFO_CONTEXT_INIT 2
#define V_FIFO_DISPLAY 4
#define V_FIFO_STEREO_DISPLAY 5
#define V_FIFO_WAIT_DISPLAY_SWITCH 6
#define V_FIFO_SYNC_AND_RESPOND 8
#define V_FIFO_MEM_WRITE 9
#define V_FIFO_MEM_WRITE_RECT 10
#define V_FIFO_MEM_READ 11
#define V_FIFO_MEM_READ_RECT 12
#define V_FIFO_MEM_CLEAR_RECT 13
#define V_FIFO_MEM_WRITE_SPRITE 14
#define V_FIFO_DOT 15
#define V_FIFO_LINE 16
#define V_FIFO_POLYLINE 17
#define V_FIFO_INTLINE 18
#define V_FIFO_INTPOLYLINE 19
#define V_FIFO_AALINE 20
#define V_FIFO_SPAN 21
#define V_FIFO_SQUARE 22
#define V_FIFO_RECTANGLE 23
#define V_FIFO_TRIANGLE 24
#define V_FIFO_AAEDGE 25
#define V_FIFO_TRISTRIP 26
#define V_FIFO_TRIFAN 27
#define V_FIFO_AFFINE 28
#define V_FIFO_WARP 29
#define V_FIFO_BITBLT 30
#define V_FIFO_BITFILL 31
#define V_FIFO_RLEHACK 32
#define V_FIFO_PALETTE 33
#define V_FIFO_TIMER_FUNCS 34
#define V_FIFO_FRAME_MARKER 35
#define V_FIFO_COMPOSITE_RECT 36
#define V_FIFO_PARTICLES 37
#define V_FIFO_TRI_FILL 38
#define V_FIFO_QSPAN 39

#define V_FIFO_CMD(opcode) ((v_u32)(opcode))
#define V_FIFO_VTX_CMD(type, opcode) (((v_u32)(type) << 16) | V_FIFO_CMD(opcode))
#define V_FIFO_FLAGS_CMD(flags, opcode) V_FIFO_VTX_CMD(flags, opcode)
#define V_FIFO_PACK_XY(x, y) ((((v_u32)(x) & 0xffffu) << 16) | ((v_u32)(y) & 0xffffu))
#define V_FIFO_LAST_PIXEL_DRAW 1
#define V_FIFO_LAST_PIXEL_OMIT 0

#define V_FIFO_FRAME_MARKER_CMD (0x5a3c0000ul | V_FIFO_FRAME_MARKER)
#define V_FIFO_FRAME_MARKER_PATTERN 0xa5c31697ul
#define V_FIFO_TIMER_RESET V_FIFO_TIMER_FUNCS
#define V_FIFO_TIMER_START(n) (V_FIFO_TIMER_FUNCS | 0x10000ul | (((v_u32) (n) & 31u) << 24))
#define V_FIFO_TIMER_STOP(n) (V_FIFO_TIMER_FUNCS | 0x20000ul | (((v_u32) (n) & 31u) << 24))
#define V_FIFO_TIMER_GET(n) (V_FIFO_TIMER_FUNCS | 0x30000ul | (((v_u32) (n) & 31u) << 24))

#define V_FIFO_SSMSK(mask) (((v_u32)(mask) & 0xffffu) << 16)
#define V_FIFO_SSOP(op) (((v_u32)(op) & 15u) << 12)
#define V_FIFO_SSSHFT(shift) (((v_u32)(shift) & 31u) << 7)
#define V_FIFO_SSREG(reg) ((v_u32)(reg) & 127u)
#define V_FIFO_STATE(op, shift, reg) (V_FIFO_SSOP(op) | V_FIFO_SSSHFT(shift) | V_FIFO_SSREG(reg))

#define V_FIFO_SRCBASE V_FIFO_STATE(1, 0, 0)
#define V_FIFO_DSTBASE V_FIFO_STATE(1, 0, 4)
#define V_FIFO_DSTFMT V_FIFO_STATE(1, 0, 6)
#define V_FIFO_PMASK V_FIFO_STATE(1, 0, 7)
#define V_FIFO_PAT V_FIFO_STATE(1, 0, 8)
#define V_FIFO_PATOFFSET V_FIFO_STATE(1, 0, 13)
#define V_FIFO_SCISSORX V_FIFO_STATE(1, 0, 14)
#define V_FIFO_SCISSORY V_FIFO_STATE(1, 0, 15)
#define V_FIFO_ZBASE V_FIFO_STATE(1, 0, 16)
#define V_FIFO_DITHEROFFSET V_FIFO_STATE(1, 0, 17)
#define V_FIFO_FGCOLORARGB V_FIFO_STATE(3, 0, 19)
#define V_FIFO_BGCOLORARGB V_FIFO_STATE(1, 0, 20)
#define V_FIFO_FOGCOLORRGB V_FIFO_STATE(1, 0, 21)
#define V_FIFO_DSTCOLORARGB V_FIFO_STATE(1, 0, 22)
#define V_FIFO_CHROMACOLOR V_FIFO_STATE(1, 0, 23)
#define V_FIFO_CHROMAMASK V_FIFO_STATE(1, 0, 26)
#define V_FIFO_ALPHATHRESHOLD V_FIFO_STATE(1, 0, 29)
#define V_FIFO_TEX4PAL V_FIFO_STATE(7, 0, 32)
#define V_FIFO_UMULTIPLIER V_FIFO_STATE(5, 0, 40)
#define V_FIFO_VMULTIPLIER V_FIFO_STATE(5, 0, 41)
#define V_FIFO_SOFFSET V_FIFO_STATE(6, 0, 42)
#define V_FIFO_TOFFSET V_FIFO_STATE(6, 0, 43)
#define V_FIFO_SRCFMT V_FIFO_STATE(1, 0, 48)
#define V_FIFO_SRCFUNC V_FIFO_STATE(1, 4, 49)
#define V_FIFO_SRCFILTER V_FIFO_STATE(1, 7, 50)
#define V_FIFO_SRCCOLORNOPAD V_FIFO_STATE(1, 9, 51)
#define V_FIFO_SWAPUV V_FIFO_STATE(1, 10, 52)
#define V_FIFO_CHROMAKEY V_FIFO_STATE(1, 11, 53)
#define V_FIFO_ZSCISSOR V_FIFO_STATE(1, 12, 54)
#define V_FIFO_SRCBGR V_FIFO_STATE(1, 13, 55)
#define V_FIFO_UMASK V_FIFO_STATE(1, 0, 56)
#define V_FIFO_VMASK V_FIFO_STATE(1, 16, 57)
#define V_FIFO_SRCSTRIDE V_FIFO_STATE(1, 0, 58)
#define V_FIFO_DSTSTRIDE V_FIFO_STATE(1, 8, 59)
#define V_FIFO_ZSTRIDE V_FIFO_STATE(1, 16, 60)
#define V_FIFO_UCLAMP V_FIFO_STATE(1, 15, 62)
#define V_FIFO_VCLAMP V_FIFO_STATE(1, 16, 63)
#define V_FIFO_ALUMODE V_FIFO_STATE(1, 0, 64)
#define V_FIFO_BLENDSRCFUNC V_FIFO_STATE(1, 4, 65)
#define V_FIFO_BLENDDSTFUNC V_FIFO_STATE(1, 8, 66)
#define V_FIFO_ZBUFMODE V_FIFO_STATE(1, 12, 67)
#define V_FIFO_ZBUFWRMODE V_FIFO_STATE(1, 16, 68)
#define V_FIFO_YUV2RGB V_FIFO_STATE(9, 18, 69)
#define V_FIFO_BLENDENABLE V_FIFO_STATE(8, 19, 70)
#define V_FIFO_DITHERENABLE V_FIFO_STATE(10, 20, 71)
#define V_FIFO_FOGENABLE V_FIFO_STATE(1, 21, 72)
#define V_FIFO_DSTRDDISABLE V_FIFO_STATE(1, 23, 74)
#define V_FIFO_DSTBGR V_FIFO_STATE(1, 24, 75)
#define V_FIFO_TRANSPREJECT V_FIFO_STATE(1, 25, 76)
#define V_FIFO_PATLENGTHM1 V_FIFO_STATE(1, 0, 80)
#define V_FIFO_PATENABLE V_FIFO_STATE(1, 16, 81)
#define V_FIFO_PATOPAQUE V_FIFO_STATE(1, 17, 82)
#define V_FIFO_Z V_FIFO_STATE(2, 0, 84)
#define V_FIFO_A V_FIFO_STATE(2, 0, 85)
#define V_FIFO_R V_FIFO_STATE(2, 0, 86)
#define V_FIFO_V V_FIFO_STATE(2, 0, 87)
#define V_FIFO_G V_FIFO_STATE(2, 0, 88)
#define V_FIFO_B V_FIFO_STATE(2, 0, 89)
#define V_FIFO_U V_FIFO_STATE(2, 0, 90)
#define V_FIFO_F V_FIFO_STATE(2, 0, 91)
#define V_FIFO_SET_CURRENT_TEXTURE V_FIFO_STATE(4, 0, 0)

#define V_INVALID_CMDLENGTH 100
#define V_INVALID_CMDADDRESS 101
#define V_INVALID_DMALASTCMD 102
#define V_VALID_DMACMDLIST 0
#define V_LOCK_CONTIGUOUS 1
#define V_LOCK_NOT_CONTIGUOUS 2
#define V_RELEASE_MAJOR 5
#define V_RELEASE_MINOR 0

struct openspeedy3d_context;

/* September 1996 Watcom DOS context layout. Unused hardware fields are reserved. */
#pragma pack(push, 4)
typedef struct {
    v_u32 *addr;
    v_u32 length;
} v_dmalist_entry;

/* Fixed packet headers. Memory-write and palette data follow the header words. */
typedef struct {
    v_u32 cmd, addr;
} v_fifo_display;

typedef struct {
    v_u32 cmd, dst_addr, byte_count;
} v_fifo_mem_write;

typedef struct {
    v_u32 cmd, dst_addr, dst_linebytes, byte_width, height;
} v_fifo_mem_write_rect;

typedef struct {
    v_u32 cmd, src_addr, byte_count;
} v_fifo_mem_read;

typedef struct {
    v_u32 cmd, src_addr, src_linebytes, byte_width, height;
} v_fifo_mem_read_rect;

typedef struct {
    v_u32 cmd, dst_addr, dst_linebytes, byte_width, height, data1;
} v_fifo_mem_clear_rect;

typedef struct {
    v_u32 cmd, start_num;
} v_fifo_palette;

typedef struct {
    v_u32 *v_addr, *p_addr;
    v_u32 size_bytes, num_pages, contiguous, lock_status;
} v_memory;

typedef struct {
    char *microcode;
    v_u16 major_version, minor_version;
    v_u32 reserved[14];
} v_verite_param;

typedef struct {
    v_u32 VidSwapRB : 1;
    v_u32 Stereoscopic : 1;
    v_u32 VideoEnable : 1;
    v_u32 PaletteEnable : 1;
    v_u32 pad1 : 12;
    v_u32 VidSwapRBEn : 1;
    v_u32 StereoscopicEn : 1;
    v_u32 VideoEnableEn : 1;
    v_u32 PaletteEnableEn : 1;
    v_u32 pad2 : 12;
} v_frame_control;

typedef struct {
    v_u32 Width, Height, Linebytes, RefreshRate, ScrnFmt;
} v_frame_timing;

typedef struct {
    v_u32 membase, iobase, memsize, avail_start, avail_end;
    v_u32 reserved[12];
    struct openspeedy3d_context *software;
    v_u32 library_reserved[15];
    v_u32 useDMA;
    v_u32 hardware_reserved[16];
    v_u16 vgaMode;
} v_verite;
#pragma pack(pop)

typedef enum {
    V_OPEN_OK = 0,
    V_OPEN_FAIL_CHECKSUM = 10,
    V_OPEN_FAIL_BOARD = 20,
    V_OPEN_FAIL_VERSION = 30,
    V_OPEN_FAIL_SELFTEST = 40,
    V_OPEN_FAIL_LOADSPD3D = 50
} v_open_status;

#ifdef __cplusplus
extern "C" {
#endif

v_open_status V_OpenVerite(v_verite *verite, void *verite_param);
int V_CloseVerite(v_verite *verite);
int V_IssueCommandsFIFO(v_verite *verite, v_dmalist_entry *first, v_dmalist_entry *last);
#define V_IssueCommands V_IssueCommandsFIFO
int V_IssueCommandsDMA(v_verite *verite, v_dmalist_entry *first, v_physaddr physical_first,
                       v_dmalist_entry *last, v_physaddr physical_last);
int V_IssueCommandsDMAAsync(v_verite *verite, v_dmalist_entry *first, v_physaddr physical_first,
                            v_dmalist_entry *last, v_physaddr physical_last);
v_dmalist_entry *V_CurrentRequest(v_verite *verite);
v_u32 V_ReadData(v_verite *verite, v_u32 *data, v_u32 len, v_byte_swap port);
v_u32 V_Stride(v_verite *verite, v_u32 linebytes);
v_u32 V_Linebytes(v_verite *verite, v_u32 stride);
int V_Frame(v_verite *verite, v_frame_control *control, v_frame_timing *timing);
int V_MemEndianSet(v_verite *verite, v_u8 mem_endian);
int V_MemEndianGet(v_verite *verite);
int V_ReadFifoStatus(v_verite *verite);
int v_GetPhysicalPages(v_verite *verite, v_memory *memory);

#ifdef __cplusplus
}
#endif

#endif
