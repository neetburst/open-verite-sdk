/* SPDX-License-Identifier: MIT */
#include <openrredline/redline.h>

static union {
    v_u32 alignment;
    v_u16 pixels[4][4];
} readback;

static int
read_primary(v_handle handle, const v_surface *surface, unsigned index)
{
    return V_ReadBuffer(handle, surface->buffer_group, index, 0, 0, 4, 4,
                        sizeof(readback.pixels[0]), &readback.alignment) == V_SUCCESS;
}

static int
run_probe(HWND window, const RECT *initial, LONG style)
{
    v_handle handle;
    v_surface *primary, *source;
    v_cmdbuffer commands;
    RECT rect;
    POINT origin = { 0, 0 };
    v_rect screen_rect;
    DEVMODEA display = { 0 };
    v_foreignAddress front, back;
    int result = 1;

    if (VL_OpenVerite(window, &handle) != VL_SUCCESS)
        return result;
    commands = V_CreateCmdBuffer(handle, 0, 0);
    if (!commands || V_GetDisplayType(handle) != V_WINDOWED_APP
        || VL_CreateSurface(handle, &primary, V_SURFACE_PRIMARY, 2, V_PIXFMT_565, 4, 4) != VL_SUCCESS
        || VL_CreateSurface(handle, &source, 0, 1, V_PIXFMT_565, 2, 2) != VL_SUCCESS
        || V_GetNumBuffers(primary->buffer_group) != 2 || V_IsBufferLost(handle, primary->buffer_group, 0))
        goto cleanup;

    result = 2;
    if (VL_FillBuffer(&commands, source, 0, 0, 0, 1, 2, 0xf800u) != VL_SUCCESS
        || VL_FillBuffer(&commands, source, 0, 1, 0, 1, 2, 0x001fu) != VL_SUCCESS
        || V_IssueCmdBufferAsync(handle, commands) != V_SUCCESS
        || V_BltDisplayBuffer(handle, primary->buffer_group, 0, NULL, source->buffer_group, 0, NULL) != V_SUCCESS
        || !read_primary(handle, primary, 0) || readback.pixels[3][1] != 0xf800u
        || readback.pixels[3][2] != 0x001fu || VL_RestoreSurface(handle, primary) != VL_SUCCESS
        || !read_primary(handle, primary, 0) || readback.pixels[3][1] != 0xf800u)
        goto cleanup;

    result = 8;
    if (!GetClientRect(window, &rect) || !ClientToScreen(window, &origin))
        goto cleanup;
    screen_rect.left = origin.x;
    screen_rect.top = origin.y;
    screen_rect.right = origin.x + rect.right;
    screen_rect.bottom = origin.y + rect.bottom;
    if (VL_FillBuffer(&commands, primary, 1, 0, 0, 4, 4, 0x07e0u) != VL_SUCCESS
        || V_IssueCmdBufferAsync(handle, commands) != V_SUCCESS
        || V_BltDisplayBuffer(handle, primary->buffer_group, 0, &screen_rect,
                              primary->buffer_group, 1, NULL) != V_SUCCESS
        || !read_primary(handle, primary, 0) || readback.pixels[3][1] != 0x07e0u)
        goto cleanup;

    result = 3;
    front = V_GetBufferAddress(primary->buffer_group, 0);
    back = V_GetBufferAddress(primary->buffer_group, 1);
    if (VL_SwapDisplaySurface(&commands, primary) != VL_FULLSCREEN_MODE_ONLY
        || VL_SetStereoDisplayBase(&commands, front, back) != VL_FULLSCREEN_MODE_ONLY
        || V_SetDisplayLinebytes(handle, 8) != V_FULLSCREEN_MODE_ONLY
        || V_SetDisplayMode(handle, 640, 480, 16, 0) != V_FULLSCREEN_MODE_ONLY
        || V_SetDisplayType(handle, V_FULLSCREEN_APP) != V_SUCCESS
        || V_GetDisplayType(handle) != V_FULLSCREEN_APP || !GetWindowRect(window, &rect)
        || rect.left != 0 || rect.top != 0 || rect.right != GetSystemMetrics(SM_CXSCREEN)
        || rect.bottom != GetSystemMetrics(SM_CYSCREEN))
        goto cleanup;

    result = 7;
    display.dmSize = sizeof(display);
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &display)
        || !display.dmPelsWidth || !display.dmPelsHeight || !display.dmBitsPerPel) {
        display.dmSize = (WORD) FIELD_OFFSET(DEVMODEA, dmICMMethod);
        if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &display)
            || !display.dmPelsWidth || !display.dmPelsHeight || !display.dmBitsPerPel) {
            HDC screen = GetDC(NULL);

            if (!screen)
                goto cleanup;
            display.dmPelsWidth = GetDeviceCaps(screen, HORZRES);
            display.dmPelsHeight = GetDeviceCaps(screen, VERTRES);
            display.dmBitsPerPel = GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES);
            display.dmDisplayFrequency = GetDeviceCaps(screen, VREFRESH);
            ReleaseDC(NULL, screen);
        }
    }
    if (V_SetDisplayMode(handle, display.dmPelsWidth, display.dmPelsHeight, display.dmBitsPerPel,
                         display.dmDisplayFrequency) != V_SUCCESS
        || V_SetDisplayLinebytes(handle, 12) != V_PARAM_ERROR || V_SetDisplayLinebytes(handle, 8) != V_SUCCESS)
        goto cleanup;

    result = 4;
    if (VL_FillBuffer(&commands, primary, 0, 0, 0, 4, 4, 0xf800u) != VL_SUCCESS
        || VL_FillBuffer(&commands, primary, 1, 0, 0, 4, 4, 0x001fu) != VL_SUCCESS
        || VL_InstallDstBuffer(&commands, primary) != VL_SUCCESS
        || VL_SetFGColorARGB(&commands, 0xff00ff00UL) != VL_SUCCESS
        || VL_TriangleFill(&commands, 0, 0, 4UL << 16, 0, 0, 4UL << 16) != VL_SUCCESS
        || VL_SwapDisplaySurface(&commands, primary) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || !read_primary(handle, primary, 0) || readback.pixels[0][0] != 0x07e0u
        || readback.pixels[3][3] != 0x001fu || !read_primary(handle, primary, 1)
        || readback.pixels[0][0] != 0xf800u)
        goto cleanup;

    result = 5;
    if (VL_SetStereoDisplayBase(&commands, front, back + 2) != VL_PARAM_ERROR
        || VL_SetStereoDisplayBase(&commands, front, back) != VL_SUCCESS
        || VL_WaitForDisplaySwitch(&commands) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || VL_SetDisplayBase(&commands, back) != VL_SUCCESS || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_SetDisplayType(handle, V_WINDOWED_APP) != V_SUCCESS || !GetWindowRect(window, &rect)
        || !EqualRect(initial, &rect) || GetWindowLongA(window, GWL_STYLE) != style)
        goto cleanup;
    result = 0;

cleanup:
    if (VL_CloseVerite(handle) != VL_SUCCESS && !result)
        result = 6;
    return result;
}

void WINAPI
openrredline_presentation_entry(void)
{
    static const char message[] = "OpenRRedline GDI blit, fullscreen flip, stereo setup and surface restore passed.\r\n";
    HWND window = CreateWindowExA(0, "STATIC", "OpenRRedline probe", WS_POPUP | WS_BORDER,
                                  12, 20, 180, 120, NULL, NULL, GetModuleHandleA(NULL), NULL);
    RECT initial;
    int result = 1;
    DWORD written;

    if (window) {
        if (GetWindowRect(window, &initial))
            result = run_probe(window, &initial, GetWindowLongA(window, GWL_STYLE));
        DestroyWindow(window);
    }
    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    ExitProcess((UINT) result);
}
