/* SPDX-License-Identifier: MIT */
#include <openrredline/redline.h>

static int error_calls;

static void __cdecl
capture_error(v_handle handle, v_routine routine, v_error error, int detail)
{
    v_routine last_routine;
    v_error last_error;
    int last_detail;

    ++error_calls;
    if (handle || routine != V_R_CreateVerite || error != V_PARAM_ERROR || detail
        || V_GetLastError(&last_routine, &last_error, &last_detail) != V_SUCCESS
        || last_routine != routine || last_error != error || last_detail != detail)
        error_calls = -1;
    /* A failing call inside the handler must not recursively dispatch the handler. */
    V_EnumVeriteBoards(NULL, 0, NULL);
}

static DWORD WINAPI
error_thread(LPVOID argument)
{
    v_routine routine;
    v_error error;
    int detail;

    (void) argument;
    if (V_GetErrorHandler() || V_GetLastError(&routine, &error, &detail) != V_NO_ERROR)
        return 1;
    if (V_EnumVeriteBoards(NULL, 0, NULL) != V_PARAM_ERROR
        || V_GetLastError(&routine, &error, &detail) != V_SUCCESS
        || routine != V_R_EnumVeriteBoards || error != V_PARAM_ERROR || detail)
        return 2;
    return 0;
}

static int
test_errors(void)
{
    v_routine routine;
    v_error error;
    int detail;
    char name[32], message[4];
    HANDLE thread;
    DWORD exit_code, thread_id;
    int passed;

    if (V_GetErrorHandler() || V_GetLastError(&routine, &error, &detail) != V_NO_ERROR
        || V_RegisterErrorHandler(capture_error) != V_SUCCESS || V_GetErrorHandler() != capture_error
        || V_CreateVerite(0, NULL, NULL, NULL) != V_PARAM_ERROR || error_calls != 1
        || V_GetFunctionName(V_R_CreateVerite, name, sizeof(name)) != V_SUCCESS
        || lstrcmpA(name, "V_CreateVerite") || V_GetErrorText(V_PARAM_ERROR, message, sizeof(message)) != V_SUCCESS
        || message[0] != 'I' || message[3] != '\0')
        return 14;
    thread = CreateThread(NULL, 0, error_thread, NULL, 0, &thread_id);
    if (!thread)
        return 15;
    passed = WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0
             && GetExitCodeThread(thread, &exit_code) && !exit_code;
    CloseHandle(thread);
    if (!passed || V_GetLastError(&routine, &error, &detail) != V_SUCCESS || routine != V_R_CreateVerite
        || error != V_PARAM_ERROR || detail || error_calls != 1
        || V_RegisterErrorHandler(NULL) != V_SUCCESS || V_GetErrorHandler())
        return 16;
    return 0;
}

static int
test_memory(v_handle handle, v_handle other, v_cmdbuffer commands)
{
    v_memory memory, owned;
    v_surface *surface;
    v_u32 original = 0, replacement[2] = { 0x07e0f800UL, 0xffff001fUL };
    v_u32 output[2];
    v_u32 space, dma;

    memory = V_AllocMemoryObject(handle, &original, sizeof(original));
    owned = V_AllocLockedMem(handle, 16);
    if (!memory || !owned || V_GetMemoryObjectAddress(memory) != &original
        || V_GetMemoryObjectSize(owned) != 16 || V_GetMemoryObjectStatus(owned) != V_PAGES_LOCKED
        || V_GetMemoryObjectStatus(memory) != V_PAGES_UNLOCKED
        || V_LockPages(other, memory) != V_PARAM_ERROR || V_LockPages(handle, memory) != V_SUCCESS
        || V_GetMemoryObjectStatus(memory) != V_PAGES_LOCKED
        || V_SetMemoryObject(memory, replacement, sizeof(replacement)) != V_SUCCESS
        || V_GetMemoryObjectAddress(memory) != replacement || V_GetMemoryObjectSize(memory) != sizeof(replacement)
        || V_GetMemoryObjectStatus(memory) != V_PAGES_UNLOCKED
        || V_LockPages(handle, memory) != V_SUCCESS || V_UnlockPages(handle, memory) != V_SUCCESS
        || V_GetMemoryObjectStatus(memory) != V_PAGES_UNLOCKED || V_FreeLockedMem(handle, owned) != V_SUCCESS)
        return 2;
    if (V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS || space != 8 || dma != 3
        || VL_CreateSurface(handle, &surface, 0, 1, V_PIXFMT_565, 2, 2) != VL_SUCCESS
        || VL_LoadBuffer(&commands, surface, 0, 4, 2, 2, memory, replacement) != VL_SUCCESS
        || V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS || space != 7 || dma != 3)
        return 3;
    V_FreeMemoryObject(handle, memory);
    replacement[0] = replacement[1] = 0;
    if (V_IssueCmdBufferAsync(handle, commands) != V_SUCCESS
        || V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS || space || dma
        || V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, 2, 2, 4, output) != V_SUCCESS
        || output[0] != 0x07e0f800UL || output[1] != 0xffff001fUL
        || V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS || space != 8 || dma != 3
        || VL_DestroySurface(handle, surface) != VL_SUCCESS)
        return 4;
    return 0;
}

static int
test_buffer(v_handle handle, v_cmdbuffer commands)
{
    v_surface *surface;
    v_buffer_group group, view, rejected;
    v_u32 output, memory, linebytes;
    v_foreignAddress base, translated;
    v_u16 *words;
    HDC dc;
    COLORREF green = RGB(0, 255, 0);

    if (VL_CreateSurface(handle, &surface, 0, 1, V_PIXFMT_565, 4, 4) != VL_SUCCESS)
        return 5;
    group = surface->buffer_group;
    base = V_GetBufferAddress(group, 0);
    linebytes = V_GetBufferLinebytes(group, 0);
    if (!base || V_GetBufferAddress(group, 1) || linebytes != 8
        || V_Linebytes(handle, V_GetBufferStride(group, 0)) != linebytes
        || V_Stride(handle, 512) != 2 || V_Linebytes(handle, 2) != 512
        || V_PointBufferGroup(handle, &view, &memory, 0, 1, V_PIXFMT_565, 4, 4, base) != V_SUCCESS
        || memory != 32 || V_GetBufferAddress(view, 0) != base
        || V_PointBufferGroup(handle, &rejected, NULL, 0, 1, V_PIXFMT_565, 4, 4, base + 2) != V_PARAM_ERROR
        || V_DestroyBufferGroup(handle, group) != V_CMDBUFFER_INUSE)
        return 6;

    words = V_LockBuffer(handle, view, 0);
    if (!words || V_LockBuffer(handle, group, 0)
        || V_GetBufferDC(group, 0, &dc) != V_CMDBUFFER_INUSE
        || V_GetBoardAddress(handle, (v_u32 *) (words + 2), &translated) != V_SUCCESS || translated != base + 4
        || V_DestroyVerite(handle) != V_CMDBUFFER_INUSE
        || V_ReadBuffer(handle, group, 0, 0, 0, 2, 1, 4, &output) != V_CMDBUFFER_INUSE
        || VL_FillBuffer(&commands, surface, 0, 0, 0, 1, 1, 32) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, commands) == V_SUCCESS)
        return 7;
    V_ResetCmdBuffer(commands);
    words[0] = 0xf800;
    words[1] = 0x001f;
    if (V_UnlockBuffer(handle, group, 0) != V_DD_UNLOCK
        || V_UnlockBuffer(handle, view, 0) != V_SUCCESS
        || V_ReadBuffer(handle, group, 0, 0, 0, 2, 1, 4, &output) != V_SUCCESS || output != 0x001ff800UL)
        return 8;

    if (V_GetBufferDC(view, 0, &dc) != V_SUCCESS || GetPixel(dc, 0, 0) != RGB(255, 0, 0)
        || V_ReleaseBufferDC(group, 0, dc) != V_DD_RELEASEDC || SetPixel(dc, 1, 0, green) != green
        || V_ReleaseBufferDC(view, 0, dc) != V_SUCCESS
        || V_ReadBuffer(handle, group, 0, 0, 0, 2, 1, 4, &output) != V_SUCCESS || output != 0x07e0f800UL
        || V_DestroyBufferGroup(handle, view) != V_SUCCESS || VL_DestroySurface(handle, surface) != VL_SUCCESS)
        return 9;
    return 0;
}

static int
test_video_memory(v_handle handle, v_cmdbuffer commands)
{
    typedef v_error (__cdecl *memory_fn)(v_handle, v_u32 *, v_u32 *);
    typedef v_error (__cdecl *largest_fn)(v_handle, v_buffer_group *, v_u32 *, v_u32);
    memory_fn query = (memory_fn) VL_GetExtensionFunction("V_GetAvailableVidMem");
    largest_fn largest = (largest_fn) VL_GetExtensionFunction("V_GetLargestBuffer");
    v_buffer_group pool, view, probe;
    v_surface *surface_view;
    v_u32 total, free_before, free_after, bytes, output;
    v_foreignAddress base;
    v_u16 *words;

    if (!query || !largest || !VL_GetExtensionFunction("V_EnumDisplayModes")
        || query(handle, &total, &free_before) != V_SUCCESS || free_before > total
        || V_PointBufferGroup(handle, &probe, &bytes, 0, 1, V_PIXFMT_565, 16, 208, 0) != V_SUCCESS
        || bytes != 16u * 208u * 2u || V_GetBufferAddress(probe, 0) || V_LockBuffer(handle, probe, 0)
        || V_DestroyBufferGroup(handle, probe) != V_SUCCESS
        || largest(handle, &pool, &bytes, 320) != V_SUCCESS || bytes < 1024u * 1024u
        || query(handle, &total, &free_after) != V_SUCCESS || free_after >= free_before)
        return 24;
    base = V_GetBufferAddress(pool, 0);
    if (!base || V_PointBufferGroup(handle, &view, NULL, 0, 1, V_PIXFMT_565, 2, 1, base + 2) != V_SUCCESS
        || V_GetBufferAddress(view, 0) != base + 2 || V_DestroyBufferGroup(handle, pool) != V_CMDBUFFER_INUSE)
        return 25;
    words = V_LockBuffer(handle, view, 0);
    if (!words || V_LockBuffer(handle, pool, 0))
        return 26;
    words[0] = 0x07e0;
    words[1] = 0x001f;
    if (V_UnlockBuffer(handle, view, 0) != V_SUCCESS
        || V_ReadBuffer(handle, pool, 0, 1, 0, 2, 1, 4, &output) != V_SUCCESS || output != 0x001f07e0u
        || V_DestroyBufferGroup(handle, view) != V_SUCCESS
        || VL_PointSurface(handle, &surface_view, 0, 1, V_PIXFMT_565, 2, 1, base + 2) != VL_SUCCESS
        || VL_FillBuffer(&commands, surface_view, 0, 0, 0, 2, 1, 0xf800) != VL_SUCCESS
        || V_DestroyBufferGroup(handle, surface_view->buffer_group) != V_SUCCESS
        || V_DestroyBufferGroup(handle, pool) != V_CMDBUFFER_INUSE
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, pool, 0, 1, 0, 2, 1, 4, &output) != V_SUCCESS || output != 0xf800f800u
        || V_DestroyBufferGroup(handle, pool) != V_SUCCESS
        || query(handle, &total, &free_after) != V_SUCCESS || free_after != free_before)
        return 27;
    return 0;
}

static int
test_byte_buffer(v_handle handle)
{
    v_buffer_group group;
    v_u8 *pixels;
    v_u32 output;
    v_foreignAddress translated;

    if (V_CreateBufferGroup(handle, &group, NULL, 0, 1, V_PIXFMT_332, 2, 2) != V_SUCCESS)
        return 10;
    pixels = V_LockBuffer(handle, group, 0);
    if (!pixels || V_GetBoardAddress(handle, (v_u32 *) pixels, &translated) != V_SUCCESS
        || translated != V_GetBufferAddress(group, 0))
        return 11;
    pixels[0] = 0xe0;
    pixels[1] = 0x1c;
    pixels[2] = 0x03;
    pixels[3] = 0xff;
    if (V_UnlockBuffer(handle, group, 0) != V_SUCCESS
        || V_ReadBuffer(handle, group, 0, 0, 0, 2, 2, 2, &output) != V_SUCCESS || output != 0xff031ce0UL
        || V_DestroyBufferGroup(handle, group) != V_SUCCESS)
        return 12;
    return 0;
}

static int
test_fifo(v_handle handle, v_cmdbuffer commands)
{
    v_buffer_group group;
    v_foreignAddress base;
    v_memory memory;
    v_u32 *packet, *cursor, data[2] = { 0x07e0ff00, 0x001fffff }, output[4];
    v_u32 space, dma;

    if (V_CreateBufferGroup(handle, &group, NULL, 0, 1, V_PIXFMT_565, 4, 2) != V_SUCCESS)
        return 17;
    base = V_GetBufferAddress(group, 0);
    cursor = V_AddToCmdList(&commands, 0);
    if (!cursor || V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS
        || space != 8 || dma != 3)
        return 28;
    cursor[0] = 13;
    cursor[1] = base;
    packet = V_AddToCmdList(&commands, 6);
    if (packet != cursor || packet[0] != 13 || packet[1] != base)
        return 18;
    packet[2] = 8;
    packet[3] = 8;
    packet[4] = 2;
    packet[5] = 0x001ff800UL;
    if (V_RegisterSyncCmd(handle, 38) != V_PARAM_ERROR || V_RegisterSyncCmd(handle, 0x3013) != V_PARAM_ERROR
        || V_RegisterSyncCmd(handle, 0x1234) != V_SUCCESS
        || V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS || space != 2 || dma != 3)
        return 19;
    packet = V_AddToCmdList(&commands, 2);
    if (!packet || V_AddToCmdList(&commands, 1))
        return 20;
    packet[0] = 0x1234;
    packet[1] = 0x9876; /* An invalid tail must prevent all writes by this submission. */
    if (V_IssueCmdBuffer(handle, commands) != V_CANNOT_ISSUE_COMMANDS
        || V_ReadBuffer(handle, group, 0, 0, 0, 4, 2, 8, output) != V_SUCCESS || output[0] || output[3])
        return 21;
    packet[1] = 8;
    if (V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, group, 0, 0, 0, 4, 2, 8, output) != V_SUCCESS
        || output[0] != 0xf800001fUL || output[3] != 0xf800001fUL)
        return 22;

    packet = V_AddToCmdList(&commands, 5);
    memory = V_AllocMemoryObject(handle, data, sizeof(data));
    if (!packet || !memory)
        return 23;
    packet[0] = 10;
    packet[1] = base + 2;
    packet[2] = 8;
    packet[3] = 4;
    packet[4] = 2;
    if (V_AddToDMAList(&commands, V_SHORT_FIFO_PORT, memory, data, 3) != V_PARAM_ERROR
        || V_AddToDMAList(&commands, V_SHORT_FIFO_PORT, memory, data, 2) != V_SUCCESS
        || V_GetCmdBufferFreeSpace(commands, &space, &dma) != V_SUCCESS || space != 3 || dma != 2)
        return 24;
    V_FreeMemoryObject(handle, memory);
    data[0] = data[1] = 0;
    if (V_IssueCmdBufferAsync(handle, commands) != V_SUCCESS || V_QueryCmdBuffer(handle, commands) != V_CMDBUFFER_AVAIL
        || V_ReadBuffer(handle, group, 0, 0, 0, 4, 2, 8, output) != V_SUCCESS
        || output[0] != 0xff00001fUL || output[1] != 0xf80007e0UL
        || output[2] != 0xffff001fUL || output[3] != 0xf800001fUL)
        return 25;

    packet = V_AddToCmdList(&commands, 4);
    if (!packet)
        return 26;
    packet[0] = 9;
    packet[1] = base + 15;
    packet[2] = 1;
    packet[3] = 0x00120000;
    if (V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, group, 0, 0, 0, 4, 2, 8, output) != V_SUCCESS
        || output[3] != 0x1200001fUL || V_DestroyBufferGroup(handle, group) != V_SUCCESS)
        return 27;
    return 0;
}

static int
queue_words(v_cmdbuffer *commands, const v_u32 *words, unsigned count)
{
    v_u32 *packet = V_AddToCmdList(commands, count);
    unsigned i;

    if (!packet)
        return 0;
    for (i = 0; i < count; ++i)
        packet[i] = words[i];
    return 1;
}

static int
test_fifo_rendering(v_handle handle)
{
    v_buffer_group dst, texture;
    v_cmdbuffer commands = V_CreateCmdBuffer(handle, 4, 256);
    v_u32 geometry[] = {
        2, 0x1004, 0, 0x1006, V_PIXFMT_565, 0x3013, 0xffff0000UL,
        38, 0, 0, 4UL << 16, 0, 0, 4UL << 16
    };
    const v_u32 host[] = { 41, 0x00040004, 0x00010002, 2 };
    v_u32 chroma[] = {
        9, 0, 8, 0xf800f800UL, 0xf800f800UL, 0x3013, 0xff0000ffUL, 31, 0, 0x00080008UL,
        0x1000, 0, 0x1030, V_PIXFMT_565, 0x1231, V_SRCFUNC_REPLACE,
        0x15b5, 1, 0x1017, 0xf8000000UL, 0x101a, 0xffff0000UL, 0x1ccc, 1,
        38, 0, 0, 4UL << 16, 0, 0, 4UL << 16
    };
    v_u32 line[] = { 0x13300000UL, 0x00ff00ffUL, 0x12000100UL, 0x07000600UL, 0x07000700UL };
    v_u32 host_top = 0x07e0f800UL, host_bottom = 0xffff1f00UL;
    v_u32 *tail;
    union {
        v_u32 alignment;
        v_u16 pixels[8][8];
    } out;

    if (!commands || V_CreateBufferGroup(handle, &dst, NULL, 0, 1, V_PIXFMT_565, 8, 8) != V_SUCCESS
        || V_CreateBufferGroup(handle, &texture, NULL, 0, 1, V_PIXFMT_565, 2, 2) != V_SUCCESS)
        return 28;
    geometry[2] = V_GetBufferAddress(dst, 0);
    if (!queue_words(&commands, geometry, sizeof(geometry) / sizeof(*geometry)))
        return 29;
    tail = V_AddToCmdList(&commands, 1);
    if (!tail)
        return 29;
    *tail = 0xdead;
    if (V_IssueCmdBuffer(handle, commands) != V_CANNOT_ISSUE_COMMANDS
        || V_ReadBuffer(handle, dst, 0, 0, 0, 8, 8, 16, &out.alignment) != V_SUCCESS || out.pixels[0][0])
        return 30;
    *tail = 8;
    if (V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, dst, 0, 0, 0, 8, 8, 16, &out.alignment) != V_SUCCESS
        || out.pixels[0][0] != 0xf800 || out.pixels[3][3])
        return 31;

    /* A complete packet supplied through the byte-swap port. Its command
       headers and XY data become native FIFO words before decoding. */
    if (V_AddToDMAList(&commands, V_BYTE_FIFO_PORT, NULL, line, sizeof(line) / sizeof(*line)) != V_SUCCESS
        || !queue_words(&commands, host, sizeof(host) / sizeof(*host))
        || V_AddToDMAList(&commands, V_WORD_FIFO_PORT, NULL, &host_top, 1) != V_SUCCESS
        || V_AddToDMAList(&commands, V_OTHER_FIFO_PORT, NULL, &host_bottom, 1) != V_SUCCESS
        || V_IssueCmdBufferAsync(handle, commands) != V_SUCCESS
        || V_QueryCmdBuffer(handle, commands) != V_CMDBUFFER_AVAIL
        || V_ReadBuffer(handle, dst, 0, 0, 0, 8, 8, 16, &out.alignment) != V_SUCCESS
        || out.pixels[7][6] != 0x07e0 || out.pixels[7][7] != 0x07e0
        || out.pixels[4][4] != 0xf800 || out.pixels[4][5] != 0x07e0
        || out.pixels[5][4] != 0x001f || out.pixels[5][5] != 0xffff)
        return 32;

    chroma[1] = chroma[11] = V_GetBufferAddress(texture, 0);
    if (!queue_words(&commands, chroma, sizeof(chroma) / sizeof(*chroma))
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS)
        return 33;
    if (V_ReadBuffer(handle, dst, 0, 0, 0, 8, 8, 16, &out.alignment) != V_SUCCESS
        || out.pixels[0][0] != 0x001f || out.pixels[1][1] != 0x001f)
        return 34;
    chroma[19] = 0x07e00000UL;
    if (!queue_words(&commands, chroma, sizeof(chroma) / sizeof(*chroma))
        || V_IssueCmdBuffer(handle, commands) != V_SUCCESS
        || V_ReadBuffer(handle, dst, 0, 0, 0, 8, 8, 16, &out.alignment) != V_SUCCESS
        || out.pixels[0][0] != 0xf800 || out.pixels[1][1] != 0xf800)
        return 35;
    if (V_DestroyCmdBuffer(commands) != V_SUCCESS
        || V_DestroyBufferGroup(handle, texture) != V_SUCCESS || V_DestroyBufferGroup(handle, dst) != V_SUCCESS)
        return 36;
    return 0;
}

static int
run_probe(void)
{
    v_handle handle, other;
    v_cmdbuffer commands;
    v_verite_info info;
    int status;

    status = test_errors();
    if (status)
        return status;
    if (sizeof(info) != 20 || V_EnumVeriteBoards(NULL, 0, &info) != V_SUCCESS || info.busMaster
        || V_EnumVeriteBoards(NULL, 1, &info) != V_CANNOT_GET_BOARDINFO
        || V_CreateVerite(0, NULL, &handle, NULL) != V_SUCCESS
        || V_CreateVerite(0, NULL, &other, NULL) != V_SUCCESS
        || V_GetUseDMA(handle) || V_GetUserPrivate(handle))
        return 1;
    V_SetUserPrivate(handle, 0x1248);
    V_SetUserPrivate(other, 0x8421);
    commands = V_CreateCmdBuffer(handle, 3, 32);
    if (!commands || V_GetUserPrivate(handle) != 0x1248 || V_GetUserPrivate(other) != 0x8421)
        return 1;
    status = test_memory(handle, other, commands);
    if (!status)
        status = test_buffer(handle, commands);
    if (!status)
        status = test_video_memory(handle, commands);
    if (!status)
        status = test_byte_buffer(handle);
    if (!status)
        status = test_fifo(handle, commands);
    if (!status)
        status = test_fifo_rendering(handle);
    if (!status && (V_DestroyCmdBuffer(commands) != V_SUCCESS
                    || V_DestroyVerite(other) != V_SUCCESS || V_DestroyVerite(handle) != V_SUCCESS))
        status = 13;
    return status;
}

void WINAPI
openrredline_verite_entry(void)
{
    static const char message[] = "OpenRRedline memory, buffers, GDI, thread-local errors and raw FIFO probes passed.\r\n";
    int result = run_probe();
    DWORD written;

    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    ExitProcess((UINT) result);
}
