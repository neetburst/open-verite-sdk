/* SPDX-License-Identifier: MIT */
#include "error.h"

struct thread_error {
    v_error_handler handler;
    v_routine routine;
    v_error error;
    int detail;
    int notifying;
};

struct error_label {
    int code;
    const char *text;
};

static DWORD thread_error_index;
static const struct error_label routine_names[] = {
    { V_R_CreateCmdBuffer, "V_CreateCmdBuffer" },
    { V_R_IssueCmdBuffer, "V_IssueCmdBuffer" },
    { V_R_IssueCmdBufferAsync, "V_IssueCmdBufferAsync" },
    { V_R_QueryCmdBuffer, "V_QueryCmdBuffer" },
    { V_R_DestroyCmdBuffer, "V_DestroyCmdBuffer" },
    { V_R_ResetCmdBuffer, "V_ResetCmdBuffer" },
    { V_R_SetCmdBufferCallBack, "V_SetCmdBufferCallBack" },
    { V_R_GetCmdBufferCallBack, "V_GetCmdBufferCallBack" },
    { V_R_AddToCmdList, "V_AddToCmdList" },
    { V_R_AddToDMAList, "V_AddToDMAList" },
    { V_R_EnumVeriteBoards, "V_EnumVeriteBoards" },
    { V_R_CreateVerite, "V_CreateVerite" },
    { V_R_DestroyVerite, "V_DestroyVerite" },
    { V_R_CurrentRequest, "V_CurrentRequest" },
    { V_R_AllocMemoryObject, "V_AllocMemoryObject" },
    { V_R_FreeMemoryObject, "V_FreeMemoryObject" },
    { V_R_AllocLockedMem, "V_AllocLockedMem" },
    { V_R_FreeLockedMem, "V_FreeLockedMem" },
    { V_R_LockPages, "V_LockPages" },
    { V_R_UnlockPages, "V_UnlockPages" },
    { V_R_Linebytes, "V_Linebytes" },
    { V_R_Stride, "V_Stride" },
    { V_R_GetUserPrivate, "V_GetUserPrivate" },
    { V_R_SetUserPrivate, "V_SetUserPrivate" },
    { V_R_RegisterErrorHandler, "V_RegisterErrorHandler" },
    { V_R_GetFunctionName, "V_GetFunctionName" },
    { V_R_GetErrorText, "V_GetErrorText" },
    { V_R_GetLastError, "V_GetLastError" },
    { V_R_GetErrorHandler, "V_GetErrorHandler" },
    { V_R_CreateBufferGroup, "V_CreateBufferGroup" },
    { V_R_IsBufferLost, "V_IsBufferLost" },
    { V_R_RestoreBufferGroup, "V_RestoreBufferGroup" },
    { V_R_PointBufferGroup, "V_PointBufferGroup" },
    { V_R_BltDisplayBuffer, "V_BltDisplayBuffer" },
    { V_R_LockBuffer, "V_LockBuffer" },
    { V_R_UnlockBuffer, "V_UnlockBuffer" },
    { V_R_DestroyBufferGroup, "V_DestroyBufferGroup" },
    { V_R_SetDisplayMode, "V_SetDisplayMode" },
    { V_R_SetDisplayType, "V_SetDisplayType" },
    { V_R_GetDisplayType, "V_GetDisplayType" },
    { V_R_GetCmdBufferHandle, "V_GetCmdBufferHandle" },
    { V_R_GetUseDMA, "V_GetUseDMA" },
    { V_R_GetBufferLinebytes, "V_GetBufferLinebytes" },
    { V_R_GetBufferStride, "V_GetBufferStride" },
    { V_R_GetBufferAddress, "V_GetBufferAddress" },
    { V_R_SwapBuffers, "V_SwapBuffers" },
    { V_R_GetBufferDC, "V_GetBufferDC" },
    { V_R_ReleaseBufferDC, "V_ReleaseBufferDC" },
    { V_R_RestoreBuffer, "V_RestoreBuffer" },
    { V_R_SetDisplayLinebytes, "V_SetDisplayLinebytes" },
    { V_R_ReadBuffer, "V_ReadBuffer" },
};

static const struct error_label error_texts[] = {
    { V_SUCCESS, "Operation completed successfully" },
    { V_PARAM_ERROR, "Invalid argument" },
    { V_ALLOC_FAILED, "Could not allocate memory" },
    { V_CMDBUFFER_INUSE, "The buffer is in use" },
    { V_CMDBUFFER_AVAIL, "The command buffer is ready" },
    { V_CMDBUFFER_TOO_SMALL, "The command buffer has insufficient space" },
    { V_CMDBUFFER_NO_DMAENTRIES, "The DMA list has insufficient space" },
    { V_LOCK_PAGES_FAILED, "Could not lock memory pages" },
    { V_CANNOT_ISSUE_COMMANDS, "Could not submit the command buffer" },
    { V_CANNOT_SWAP_WINDOWED_SURFACES, "Windowed surfaces cannot be flipped" },
    { V_CANNOT_LOAD_UCODE, "Could not load microcode" },
    { V_CANNOT_GET_BOARDINFO, "The requested adapter is unavailable" },
    { V_OPEN_FAIL_VXD, "Could not open the display driver" },
    { V_NO_ERROR, "No previous error was recorded" },
    { V_IOCTL_VERITE_LOCK_PAGES, "The display driver rejected the page lock" },
    { V_IOCTL_VERITE_ALLOC_LOCKED_MEM, "The display driver rejected the locked allocation" },
    { V_PAGE_CHECK, "Memory page validation failed" },
    { V_FAILED, "The operation failed" },
    { V_DD_DIRECTDRAWCREATE, "Could not create DirectDraw" },
    { V_DD_DIRECTDRAW2CREATE, "Could not obtain DirectDraw 2" },
    { V_DD_SETLEVEL, "Could not set the DirectDraw cooperation level" },
    { V_DD_RESTOREDISPLAYMODE, "Could not restore the display mode" },
    { V_DD_SETDISPLAYMODE, "Could not change the display mode" },
    { V_DD_CREATECLIPPER, "Could not create a clipper" },
    { V_DD_CREATESURFACE, "Could not create the display surface" },
    { V_DD_SETCLIPPER, "Could not attach the clipper" },
    { V_DD_ISLOST, "Could not query the display surface" },
    { V_DD_RESTORE, "Could not restore the display surface" },
    { V_DD_LOCK, "Could not lock the surface" },
    { V_DD_BLT, "Could not copy the surface" },
    { V_IOCTL_GET_VERITE_INFO, "The display driver could not provide adapter information" },
    { V_BAD_PIXFMT, "Unsupported pixel format" },
    { V_VERITE_COMMAND_ERR, "The display driver rejected the command" },
    { V_INVALID_BUFFER, "Invalid surface buffer index" },
    { V_DD_UNLOCK, "Could not unlock the surface" },
    { V_DD_GETDC, "Could not acquire a device context" },
    { V_DD_RELEASEDC, "Could not release the device context" },
    { V_SUBSURFACE_ERROR, "The requested surface view is unavailable" },
    { V_CANNOT_OBTAIN_DC, "Could not acquire the display device context" },
    { V_OUT_OF_VIDEO_MEMORY, "Insufficient display memory" },
    { V_FULLSCREEN_MODE_ONLY, "This operation requires fullscreen mode" },
};

BOOL WINAPI
openrredline_error_entry(HINSTANCE module, DWORD event, LPVOID reserved)
{
    struct thread_error *thread;

    (void) module;
    if (event == DLL_PROCESS_ATTACH) {
        thread_error_index = TlsAlloc();
        return thread_error_index != TLS_OUT_OF_INDEXES;
    }
    if (event == DLL_THREAD_DETACH || (event == DLL_PROCESS_DETACH && !reserved)) {
        thread = TlsGetValue(thread_error_index);
        if (thread) {
            TlsSetValue(thread_error_index, NULL);
            HeapFree(GetProcessHeap(), 0, thread);
        }
        if (event == DLL_PROCESS_DETACH)
            TlsFree(thread_error_index);
    }
    return TRUE;
}

static struct thread_error *
get_thread_error(int create)
{
    struct thread_error *thread = TlsGetValue(thread_error_index);

    if (!thread && create) {
        thread = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*thread));
        if (thread && !TlsSetValue(thread_error_index, thread)) {
            HeapFree(GetProcessHeap(), 0, thread);
            return NULL;
        }
    }
    return thread;
}

v_error
rr_report_error(v_handle handle, v_routine routine, v_error error, int detail)
{
    struct thread_error *thread = get_thread_error(1);

    if (thread && !thread->notifying) {
        thread->routine = routine;
        thread->error = error;
        thread->detail = detail;
        if (thread->handler) {
            thread->notifying = 1;
            thread->handler(handle, routine, error, detail);
            thread->notifying = 0;
        }
    }
    return error;
}

v_error __cdecl
V_RegisterErrorHandler(v_error_handler handler)
{
    struct thread_error *thread = get_thread_error(handler != NULL);

    if (!thread)
        return handler ? V_FAILED : V_SUCCESS;
    thread->handler = handler;
    return V_SUCCESS;
}

v_error_handler __cdecl
V_GetErrorHandler(void)
{
    struct thread_error *thread = get_thread_error(0);

    return thread ? thread->handler : NULL;
}

v_error __cdecl
V_GetLastError(v_routine *routine, v_error *error, int *detail)
{
    struct thread_error *thread = get_thread_error(0);

    if (!routine || !error || !detail)
        return V_PARAM_ERROR;
    if (!thread || !thread->error)
        return V_NO_ERROR;
    *routine = thread->routine;
    *error = thread->error;
    *detail = thread->detail;
    return V_SUCCESS;
}

static v_error
lookup(const struct error_label *labels, unsigned count, int code, char *text, int capacity)
{
    unsigned i;

    if (!text || capacity <= 0)
        return V_PARAM_ERROR;
    for (i = 0; i < count; ++i) {
        if (labels[i].code == code) {
            lstrcpynA(text, labels[i].text, capacity);
            return V_SUCCESS;
        }
    }
    *text = '\0';
    return V_PARAM_ERROR;
}

v_error __cdecl
V_GetFunctionName(v_routine routine, char *text, int capacity)
{
    return lookup(routine_names, sizeof(routine_names) / sizeof(*routine_names), routine, text, capacity);
}

v_error __cdecl
V_GetErrorText(v_error error, char *text, int capacity)
{
    return lookup(error_texts, sizeof(error_texts) / sizeof(*error_texts), error, text, capacity);
}
