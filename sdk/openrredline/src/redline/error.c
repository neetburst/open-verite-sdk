/* SPDX-License-Identifier: MIT */
#include "../commands.h"

struct rl_error_state {
    vl_error_handler handler;
    vl_error code;
    vl_routine origin;
    int busy;
};

struct rl_label {
    int code;
    const char *label;
};

static DWORD rl_error_slot;
static char extension_list[] = "";

static const struct rl_label messages[] = {
    { VL_SUCCESS, "Operation completed successfully" },
    { VL_PARAM_ERROR, "Invalid argument" },
    { VL_ALLOC_FAILED, "Unable to allocate memory" },
    { VL_BAD_PIXFMT, "Unsupported pixel format" },
    { VL_ADDTOCMDLIST_FAILED, "Could not record the command" },
    { VL_FULLSCREEN_MODE_ONLY, "Fullscreen mode is required" },
    { VL_REQUIRES_BACK_BUFFER, "A back buffer is required" },
    { VL_NO_ERROR, "No prior error has been recorded" },
    { VL_OPEN_FAILED, "Could not open the rendering context" },
    { VL_CANNOT_GET_HANDLE, "No rendering context is available" },
    { VL_FAILED, "Operation failed" }
};

static const struct rl_label routines[] = {
    { VL_R_OpenVerite, "VL_OpenVerite" },
    { VL_R_CloseVerite, "VL_CloseVerite" },
    { VL_R_MemWrite, "VL_MemWrite" },
    { VL_R_MemWriteRect, "VL_MemWriteRect" },
    { VL_R_MemFill, "VL_MemFill" },
    { VL_R_MemFillRect, "VL_MemFillRect" },
    { VL_R_SetDisplayBase, "VL_SetDisplayBase" },
    { VL_R_SetStereoDisplayBase, "VL_SetStereoDisplayBase" },
    { VL_R_SetPalette, "VL_SetPalette" },
    { VL_R_WaitForDisplaySwitch, "VL_WaitForDisplaySwitch" },
    { VL_R_Sync, "VL_Sync" },
    { VL_R_SetTexturePalette, "VL_SetTexturePalette" },
    { VL_R_SwapDisplaySurface, "VL_SwapDisplaySurface" },
    { VL_R_FillBuffer, "VL_FillBuffer" },
    { VL_R_LoadBuffer, "VL_LoadBuffer" },
    { VL_R_InstallDstBuffer, "VL_InstallDstBuffer" },
    { VL_R_InstallTextureMap, "VL_InstallTextureMap" },
    { VL_R_InstallTextureMapBasic, "VL_InstallTextureMapBasic" },
    { VL_R_InstallZBuffer, "VL_InstallZBuffer" },
    { VL_R_CopyBuffer, "VL_CopyBuffer" },
    { VL_R_BitfillNoPat, "VL_BitfillNoPat" },
    { VL_R_BitfillPatTransparent, "VL_BitfillPatTransparent" },
    { VL_R_BitfillPatOpaque, "VL_BitfillPatOpaque" },
    { VL_R_ContextInit, "VL_ContextInit" },
    { VL_R_SetSrcBase, "VL_SetSrcBase" },
    { VL_R_SetSrcFmt, "VL_SetSrcFmt" },
    { VL_R_SetSrcFunc, "VL_SetSrcFunc" },
    { VL_R_SetSrcFilter, "VL_SetSrcFilter" },
    { VL_R_SetSrcColorNoPad, "VL_SetSrcColorNoPad" },
    { VL_R_SetSwapUV, "VL_SetSwapUV" },
    { VL_R_SetChromaKey, "VL_SetChromaKey" },
    { VL_R_SetZScissorEnable, "VL_SetZScissorEnable" },
    { VL_R_SetSrcBGR, "VL_SetSrcBGR" },
    { VL_R_SetUClamp, "VL_SetUClamp" },
    { VL_R_SetVClamp, "VL_SetVClamp" },
    { VL_R_SetUMask, "VL_SetUMask" },
    { VL_R_SetVMask, "VL_SetVMask" },
    { VL_R_SetUMultiplier, "VL_SetUMultiplier" },
    { VL_R_SetVMultiplier, "VL_SetVMultiplier" },
    { VL_R_SetSOffset, "VL_SetSOffset" },
    { VL_R_SetTOffset, "VL_SetTOffset" },
    { VL_R_SetSrcStride, "VL_SetSrcStride" },
    { VL_R_SetDstStride, "VL_SetDstStride" },
    { VL_R_SetZStride, "VL_SetZStride" },
    { VL_R_SetDstBase, "VL_SetDstBase" },
    { VL_R_SetALUMode, "VL_SetALUMode" },
    { VL_R_SetBlendSrcFunc, "VL_SetBlendSrcFunc" },
    { VL_R_SetBlendDstFunc, "VL_SetBlendDstFunc" },
    { VL_R_SetZBufMode, "VL_SetZBufMode" },
    { VL_R_SetZBufWrMode, "VL_SetZBufWrMode" },
    { VL_R_SetYUV2RGB, "VL_SetYUV2RGB" },
    { VL_R_SetBlendEnable, "VL_SetBlendEnable" },
    { VL_R_SetDitherEnable, "VL_SetDitherEnable" },
    { VL_R_SetFogEnable, "VL_SetFogEnable" },
    { VL_R_SetDstRdDisable, "VL_SetDstRdDisable" },
    { VL_R_SetDstBGR, "VL_SetDstBGR" },
    { VL_R_SetTranspReject, "VL_SetTranspReject" },
    { VL_R_SetAlphaThreshold, "VL_SetAlphaThreshold" },
    { VL_R_SetDstFmt, "VL_SetDstFmt" },
    { VL_R_SetPMask, "VL_SetPMask" },
    { VL_R_SetPat, "VL_SetPat" },
    { VL_R_SetPatLength, "VL_SetPatLength" },
    { VL_R_SetPatEnable, "VL_SetPatEnable" },
    { VL_R_SetPatOpaque, "VL_SetPatOpaque" },
    { VL_R_SetPatOffset, "VL_SetPatOffset" },
    { VL_R_SetScissorX, "VL_SetScissorX" },
    { VL_R_SetScissorY, "VL_SetScissorY" },
    { VL_R_SetZBase, "VL_SetZBase" },
    { VL_R_SetDitherOffset, "VL_SetDitherOffset" },
    { VL_R_SetFGColorABGR, "VL_SetFGColorABGR" },
    { VL_R_SetFGColorARGB, "VL_SetFGColorARGB" },
    { VL_R_SetBGColorABGR, "VL_SetBGColorABGR" },
    { VL_R_SetBGColorARGB, "VL_SetBGColorARGB" },
    { VL_R_SetFogColorBGR, "VL_SetFogColorBGR" },
    { VL_R_SetFogColorRGB, "VL_SetFogColorRGB" },
    { VL_R_SetDstColorABGR, "VL_SetDstColorABGR" },
    { VL_R_SetDstColorARGB, "VL_SetDstColorARGB" },
    { VL_R_SetChromaColor, "VL_SetChromaColor" },
    { VL_R_SetChromaMask, "VL_SetChromaMask" },
    { VL_R_SetCurrentTexture, "VL_SetCurrentTexture" },
    { VL_R_SetZ, "VL_SetZ" },
    { VL_R_SetR, "VL_SetR" },
    { VL_R_SetG, "VL_SetG" },
    { VL_R_SetB, "VL_SetB" },
    { VL_R_SetA, "VL_SetA" },
    { VL_R_SetF, "VL_SetF" },
    { VL_R_SetU, "VL_SetU" },
    { VL_R_SetV, "VL_SetV" },
    { VL_R_VertexSize, "VL_VertexSize" },
    { VL_R_QOffset, "VL_QOffset" },
    { VL_R_QNormalize, "VL_QNormalize" },
    { VL_R_Dot, "VL_Dot" },
    { VL_R_Line, "VL_Line" },
    { VL_R_Polyline, "VL_Polyline" },
    { VL_R_IntLine, "VL_IntLine" },
    { VL_R_IntPolyline, "VL_IntPolyline" },
    { VL_R_AALine, "VL_AALine" },
    { VL_R_AAEdge, "VL_AAEdge" },
    { VL_R_Span, "VL_Span" },
    { VL_R_Square, "VL_Square" },
    { VL_R_Rectangle, "VL_Rectangle" },
    { VL_R_Triangle, "VL_Triangle" },
    { VL_R_TriangleNormQ, "VL_TriangleNormQ" },
    { VL_R_Tristrip, "VL_Tristrip" },
    { VL_R_Trifan, "VL_Trifan" },
    { VL_R_TriangleFill, "VL_TriangleFill" },
    { VL_R_Affine, "VL_Affine" },
    { VL_R_Warp, "VL_Warp" },
    { VL_R_Bitblt, "VL_Bitblt" },
    { VL_R_CompositeRect, "VL_CompositeRect" },
    { VL_R_Bitfill, "VL_Bitfill" },
    { VL_R_BitbltMem, "VL_BitbltMem" },
    { VL_R_Lookup, "VL_Lookup" },
    { VL_R_MemWriteSprite, "VL_MemWriteSprite" },
    { VL_R_Particles, "VL_Particles" },
    { VL_R_QSpan, "VL_QSpan" },
    { VL_R_FrameMarker, "VL_FrameMarker" },
    { VL_R_RegisterErrorHandler, "VL_RegisterErrorHandler" },
    { VL_R_GetFunctionName, "VL_GetFunctionName" },
    { VL_R_GetErrorText, "VL_GetErrorText" },
    { VL_R_GetLastError, "VL_GetLastError" },
    { VL_R_GetExtensions, "VL_GetExtensions" },
    { VL_R_GetErrorHandler, "VL_GetErrorHandler" },
    { VL_R_CreateSurface, "VL_CreateSurface" },
    { VL_R_DestroySurface, "VL_DestroySurface" },
    { VL_R_SetSurfaceChromaKey, "VL_SetSurfaceChromaKey" },
    { VL_R_SetSurfaceChromaColor, "VL_SetSurfaceChromaColor" },
    { VL_R_SetSurfaceChromaMask, "VL_SetSurfaceChromaMask" },
    { VL_R_SetSurfaceColorPad, "VL_SetSurfaceColorPad" },
    { VL_R_SetSurfaceBGR, "VL_SetSurfaceBGR" },
    { VL_R_SetSurfaceClamp, "VL_SetSurfaceClamp" },
    { VL_R_SetSurfaceTexturePalette, "VL_SetSurfaceTexturePalette" },
    { VL_R_PointSurface, "VL_PointSurface" },
    { VL_R_RestoreSurface, "VL_RestoreSurface" },
    { 0, NULL }
};

BOOL WINAPI
openrredline_redline_entry(HINSTANCE module, DWORD event, LPVOID reserved)
{
    struct rl_error_state *state;
    (void) module;

    switch (event) {
        case DLL_PROCESS_ATTACH:
            rl_error_slot = TlsAlloc();
            return rl_error_slot != TLS_OUT_OF_INDEXES;
        case DLL_PROCESS_DETACH:
        case DLL_THREAD_DETACH:
            if (event == DLL_PROCESS_DETACH && reserved)
                break;
            state = TlsGetValue(rl_error_slot);
            if (state)
                HeapFree(GetProcessHeap(), 0, state);
            if (event == DLL_PROCESS_DETACH)
                TlsFree(rl_error_slot);
            break;
    }
    return TRUE;
}

static struct rl_error_state *
error_state(void)
{
    struct rl_error_state *state = TlsGetValue(rl_error_slot);

    if (!state) {
        state = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*state));
        if (state && !TlsSetValue(rl_error_slot, state)) {
            HeapFree(GetProcessHeap(), 0, state);
            state = NULL;
        }
    }
    return state;
}

vl_error
openrredline_report(v_handle handle, const char *name, vl_error error)
{
    const struct rl_label *routine;
    struct rl_error_state *state;

    if (error == VL_SUCCESS)
        return error;
    for (routine = routines; routine->label; ++routine)
        if (!lstrcmpA(routine->label, name))
            break;
    if (routine->label && (state = error_state()) != NULL && !state->busy) {
        state->origin = routine->code;
        state->code = error;
        if (state->handler) {
            state->busy = 1;
            state->handler(handle, state->origin, error, 0);
            state->busy = 0;
        }
    }
    return error;
}

vl_error __cdecl
VL_RegisterErrorHandler(vl_error_handler handler)
{
    struct rl_error_state *state = handler ? error_state() : TlsGetValue(rl_error_slot);

    if (state)
        state->handler = handler;
    return state || !handler ? VL_SUCCESS : VL_ALLOC_FAILED;
}

vl_error_handler __cdecl
VL_GetErrorHandler(void)
{
    struct rl_error_state *state = TlsGetValue(rl_error_slot);
    return state ? state->handler : NULL;
}

vl_error __cdecl
VL_GetLastError(vl_error *error, vl_routine *routine, int *detail)
{
    struct rl_error_state *state = TlsGetValue(rl_error_slot);

    if (!error || !routine || !detail)
        return VL_PARAM_ERROR;
    if (!state || !state->code)
        return VL_NO_ERROR;
    *error = state->code;
    *routine = state->origin;
    *detail = 0;
    return VL_SUCCESS;
}

static vl_error
lookup_label(const struct rl_label *labels, unsigned count, int code, LPSTR text, int capacity)
{
    unsigned i;

    if (!text || capacity <= 0)
        return VL_PARAM_ERROR;
    for (i = 0; i < count; ++i) {
        if (labels[i].code == code && labels[i].label) {
            lstrcpynA(text, labels[i].label, capacity);
            return VL_SUCCESS;
        }
    }
    text[0] = '\0';
    return VL_PARAM_ERROR;
}

vl_error __cdecl
VL_GetFunctionName(vl_routine routine, LPSTR text, int capacity)
{
    return lookup_label(routines, sizeof(routines) / sizeof(*routines), routine, text, capacity);
}

vl_error __cdecl
VL_GetErrorText(vl_error error, LPSTR text, int capacity)
{
    return lookup_label(messages, sizeof(messages) / sizeof(*messages), error, text, capacity);
}

char *__cdecl
VL_GetExtensions(v_handle handle)
{
    if (!handle) {
        openrredline_report(NULL, "VL_GetExtensions", VL_CANNOT_GET_HANDLE);
        return NULL;
    }
    return extension_list;
}

void *__cdecl
VL_GetExtensionFunction(char *name)
{
    if (!name || !*name)
        return NULL;
    /* No hardware-specific extensions are advertised by the software context. */
    return NULL;
}
