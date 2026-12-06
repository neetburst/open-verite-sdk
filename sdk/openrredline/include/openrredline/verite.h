/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_VERITE_H
#define OPENRREDLINE_VERITE_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long v_u32;
typedef signed long v_s32;
typedef unsigned char v_u8;
typedef unsigned short v_u16;
typedef int v_error;
typedef int v_routine;
typedef v_u32 v_foreignAddress;
typedef struct _v_verite *v_handle;
typedef struct _v_cmdbuffer *v_cmdbuffer;
typedef struct _v_buffer_group *v_buffer_group;
typedef struct _v_memory *v_memory;
typedef v_cmdbuffer (__cdecl *v_cmdbuffer_callback)(v_handle handle, v_cmdbuffer buffer);
typedef void (__cdecl *v_error_handler)(v_handle handle, v_routine routine, v_error error, int detail);

typedef struct {
    v_u32 veriteID, memMappedIoBase, memBase, memSize;
    v_u16 ioBase;
    v_u8 busMaster, vgaDevice;
} v_verite_info;

typedef enum {
    V_SURFACE_Z_BUFFER = 1,
    V_SURFACE_PRIMARY = 2,
    V_SURFACE_INTERLEAVED = 4
} v_buffer_mask;

typedef struct {
    long left, top, right, bottom;
} v_rect;

typedef enum {
    V_WINDOWED_APP = 1,
    V_FULLSCREEN_APP = 2
} v_display_type;

typedef enum {
    V_WORD_FIFO_PORT = 0,
    V_BYTE_FIFO_PORT = 1,
    V_OTHER_FIFO_PORT = 2,
    V_SHORT_FIFO_PORT = 3
} v_byte_swap;

#define V_PIXFMT_332                  1
#define V_PIXFMT_8I                   2
#define V_PIXFMT_8A                   3
#define V_PIXFMT_565                  4
#define V_PIXFMT_4444                 5
#define V_PIXFMT_1555                 6
#define V_PIXFMT_4I_565               8
#define V_PIXFMT_4I_4444              9
#define V_PIXFMT_4I_1555             10
#define V_PIXFMT_8888                12
#define V_PAGES_LOCKED             0x101
#define V_PAGES_UNLOCKED           0x102

#define V_SUCCESS                         500
#define V_PARAM_ERROR                     501
#define V_ALLOC_FAILED                    502
#define V_CMDBUFFER_INUSE                 503
#define V_CMDBUFFER_AVAIL                 504
#define V_CMDBUFFER_TOO_SMALL             505
#define V_CMDBUFFER_NO_DMAENTRIES         506
#define V_LOCK_PAGES_FAILED               508
#define V_CANNOT_ISSUE_COMMANDS           509
#define V_CANNOT_SWAP_WINDOWED_SURFACES   510
#define V_CANNOT_LOAD_UCODE               511
#define V_CANNOT_GET_BOARDINFO            512
#define V_OPEN_FAIL_VXD                   513
#define V_NO_ERROR                        514
#define V_IOCTL_VERITE_LOCK_PAGES         515
#define V_IOCTL_VERITE_ALLOC_LOCKED_MEM   516
#define V_PAGE_CHECK                      517
#define V_FAILED                          518
#define V_DD_DIRECTDRAWCREATE             519
#define V_DD_DIRECTDRAW2CREATE            520
#define V_DD_SETLEVEL                     521
#define V_DD_RESTOREDISPLAYMODE           522
#define V_DD_SETDISPLAYMODE               523
#define V_DD_CREATECLIPPER                524
#define V_DD_CREATESURFACE                525
#define V_DD_SETCLIPPER                   526
#define V_DD_ISLOST                       530
#define V_DD_RESTORE                      531
#define V_DD_LOCK                         540
#define V_DD_BLT                          547
#define V_IOCTL_GET_VERITE_INFO           548
#define V_BAD_PIXFMT                      550
#define V_VERITE_COMMAND_ERR              551
#define V_INVALID_BUFFER                  552
#define V_DD_UNLOCK                       553
#define V_DD_GETDC                        554
#define V_DD_RELEASEDC                    555
#define V_SUBSURFACE_ERROR                559
#define V_CANNOT_OBTAIN_DC                560
#define V_OUT_OF_VIDEO_MEMORY             561
#define V_FULLSCREEN_MODE_ONLY            625

#define V_R_CreateCmdBuffer             100
#define V_R_IssueCmdBuffer              101
#define V_R_IssueCmdBufferAsync         102
#define V_R_QueryCmdBuffer              103
#define V_R_DestroyCmdBuffer            104
#define V_R_ResetCmdBuffer              105
#define V_R_SetCmdBufferCallBack        106
#define V_R_GetCmdBufferCallBack        107
#define V_R_AddToCmdList                108
#define V_R_AddToDMAList                109
#define V_R_EnumVeriteBoards            110
#define V_R_CreateVerite                111
#define V_R_DestroyVerite               115
#define V_R_CurrentRequest              116
#define V_R_AllocMemoryObject           117
#define V_R_FreeMemoryObject            118
#define V_R_AllocLockedMem              119
#define V_R_FreeLockedMem               120
#define V_R_LockPages                   121
#define V_R_UnlockPages                 122
#define V_R_Linebytes                   123
#define V_R_Stride                      124
#define V_R_GetUserPrivate              125
#define V_R_SetUserPrivate              126
#define V_R_RegisterErrorHandler        127
#define V_R_GetFunctionName             128
#define V_R_GetErrorText                129
#define V_R_GetLastError                130
#define V_R_GetErrorHandler             133
#define V_R_CreateBufferGroup           134
#define V_R_IsBufferLost                135
#define V_R_RestoreBufferGroup          136
#define V_R_PointBufferGroup            137
#define V_R_BltDisplayBuffer            145
#define V_R_LockBuffer                  146
#define V_R_UnlockBuffer                147
#define V_R_DestroyBufferGroup          149
#define V_R_SetDisplayMode              150
#define V_R_SetDisplayType              151
#define V_R_GetDisplayType              152
#define V_R_GetCmdBufferHandle          153
#define V_R_GetUseDMA                   154
#define V_R_GetBufferLinebytes          155
#define V_R_GetBufferStride             156
#define V_R_GetBufferAddress            157
#define V_R_SwapBuffers                 158
#define V_R_GetBufferDC                 159
#define V_R_ReleaseBufferDC             160
#define V_R_RestoreBuffer               161
#define V_R_SetDisplayLinebytes         162
#define V_R_ReadBuffer                  163

v_error __cdecl V_RegisterErrorHandler(v_error_handler handler);
v_error_handler __cdecl V_GetErrorHandler(void);
v_error __cdecl V_GetFunctionName(v_routine routine, char *text, int capacity);
v_error __cdecl V_GetErrorText(v_error error, char *text, int capacity);
v_error __cdecl V_GetLastError(v_routine *routine, v_error *error, int *detail);

v_error __cdecl V_CreateVerite(v_u32 board, HWND window, v_handle *handle, char *microcode);
v_error __cdecl V_DestroyVerite(v_handle handle);
v_error __cdecl V_EnumVeriteBoards(HWND window, v_u32 board, v_verite_info *info);
v_u32 __cdecl V_GetUseDMA(v_handle handle);
void __cdecl V_SetUserPrivate(v_handle handle, v_u32 value);
v_u32 __cdecl V_GetUserPrivate(v_handle handle);
v_u32 __cdecl V_Stride(v_handle handle, v_u32 linebytes);
v_u32 __cdecl V_Linebytes(v_handle handle, v_u32 stride);
v_error __cdecl V_SetDisplayType(v_handle handle, v_u32 display_type);
v_u32 __cdecl V_GetDisplayType(v_handle handle);
v_error __cdecl V_SetDisplayMode(v_handle handle, v_u32 width, v_u32 height, v_u32 bpp, v_u32 refresh_rate);
v_error __cdecl V_SetDisplayLinebytes(v_handle handle, v_u32 linebytes);

v_memory __cdecl V_AllocLockedMem(v_handle handle, v_u32 size_bytes);
v_memory __cdecl V_AllocMemoryObject(v_handle handle, v_u32 *address, v_u32 size_bytes);
v_error __cdecl V_SetMemoryObject(v_memory memory, v_u32 *address, v_u32 size_bytes);
v_u32 *__cdecl V_GetMemoryObjectAddress(v_memory memory);
v_u32 __cdecl V_GetMemoryObjectSize(v_memory memory);
v_u32 __cdecl V_GetMemoryObjectStatus(v_memory memory);
void __cdecl V_FreeMemoryObject(v_handle handle, v_memory memory);
v_error __cdecl V_FreeLockedMem(v_handle handle, v_memory memory);
v_error __cdecl V_LockPages(v_handle handle, v_memory memory);
v_error __cdecl V_UnlockPages(v_handle handle, v_memory memory);

v_cmdbuffer __cdecl V_CreateCmdBuffer(v_handle handle, int dma_entries, int command_bytes);
v_error __cdecl V_DestroyCmdBuffer(v_cmdbuffer buffer);
void __cdecl V_ResetCmdBuffer(v_cmdbuffer buffer);
v_error __cdecl V_IssueCmdBuffer(v_handle handle, v_cmdbuffer buffer);
v_error __cdecl V_IssueCmdBufferAsync(v_handle handle, v_cmdbuffer buffer);
v_u32 __cdecl V_QueryCmdBuffer(v_handle handle, v_cmdbuffer buffer);
v_handle __cdecl V_GetCmdBufferHandle(v_cmdbuffer buffer);
v_error __cdecl V_GetCmdBufferFreeSpace(v_cmdbuffer buffer, v_u32 *entries, v_u32 *dma_entries);
v_u32 *__cdecl V_AddToCmdList(v_cmdbuffer *buffer, v_u32 entries);
v_error __cdecl V_AddToDMAList(v_cmdbuffer *buffer, v_u32 port, v_memory memory, v_u32 *address, v_u32 words);
v_error __cdecl V_RegisterSyncCmd(v_handle handle, v_u32 command);
void __cdecl V_SetCmdBufferCallBack(v_cmdbuffer buffer, v_cmdbuffer_callback callback);
v_cmdbuffer_callback __cdecl V_GetCmdBufferCallBack(v_cmdbuffer buffer);

v_error __cdecl V_CreateBufferGroup(v_handle handle, v_buffer_group *group, v_u32 *memory_bytes,
                                   v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height);
v_error __cdecl V_PointBufferGroup(v_handle handle, v_buffer_group *group, v_u32 *memory_bytes,
                                  v_u32 mask, v_u32 count, v_u32 format, v_u32 width, v_u32 height,
                                  v_foreignAddress address);
v_error __cdecl V_DestroyBufferGroup(v_handle handle, v_buffer_group group);
v_u32 __cdecl V_GetBufferMask(v_buffer_group group);
v_u32 __cdecl V_GetNumBuffers(v_buffer_group group);
v_u32 __cdecl V_IsBufferLost(v_handle handle, v_buffer_group group, v_u32 index);
v_error __cdecl V_RestoreBuffer(v_handle handle, v_buffer_group group, v_u32 index);
v_error __cdecl V_SwapBuffers(v_buffer_group group, v_u32 first, v_u32 second);
v_error __cdecl V_BltDisplayBuffer(v_handle handle, v_buffer_group dst, v_u32 dst_index, v_rect *dst_rect,
                                  v_buffer_group src, v_u32 src_index, v_rect *src_rect);
v_foreignAddress __cdecl V_GetBufferAddress(v_buffer_group group, v_u32 index);
v_error __cdecl V_GetBoardAddress(v_handle handle, v_u32 *address, v_foreignAddress *board_address);
void *__cdecl V_LockBuffer(v_handle handle, v_buffer_group group, v_u32 index);
v_error __cdecl V_UnlockBuffer(v_handle handle, v_buffer_group group, v_u32 index);
v_error __cdecl V_GetBufferDC(v_buffer_group group, v_u32 index, HDC *dc);
v_error __cdecl V_ReleaseBufferDC(v_buffer_group group, v_u32 index, HDC dc);
v_u32 __cdecl V_GetBufferLinebytes(v_buffer_group group, v_u32 index);
v_u32 __cdecl V_GetBufferStride(v_buffer_group group, v_u32 index);
v_error __cdecl V_ReadBuffer(v_handle handle, v_buffer_group group, v_u32 index,
                            v_u32 x, v_u32 y, v_u32 width, v_u32 height,
                            v_u32 output_pitch, v_u32 *output);

/* Returns the OpenRRedline build scaffold version. */
unsigned int __cdecl openrredline_verite_scaffold_version(void);

#ifdef __cplusplus
}
#endif

#endif
