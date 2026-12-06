/* SPDX-License-Identifier: MIT */
#ifdef __WATCOMC__
#include <stdio.h>
#include <vlib/vlib.h>

typedef v_verite *test_handle;
typedef v_cmdbuffer *test_buffer;
#define TEST_CALLBACK
#define TEST_QUEUE_OVERFLOW V_CMDLIST_OVERFLOW
#define TEST_RECORD_SUCCESS V_SUCCESS
#define TEST_RECORD_BUSY V_CMDBUFFER_INUSE
#define TEST_BAD_SUBMISSION V_PARAM_ERROR
#define TEST_SMALL_BUFFER 32
#define TEST_CREATE_BUFFER VL_CreateCmdBuffer
#define TEST_DESTROY_BUFFER VL_DestroyCmdBuffer
#define TEST_RESET VL_ResetCmdBuffer
#define TEST_QUERY VL_QueryCmdBuffer
#define TEST_ASYNC VL_IssueCmdBufferAsync
#define TEST_ISSUE VL_IssueCmdBuffer
#define TEST_INSTALL VL_InstallDstBuffer
#define TEST_TRIANGLE VL_TriangleFill
#define TEST_COLOR VL_SetFGColorARGB
#define TEST_INIT VL_ContextInit
#define TEST_DESTROY_SURFACE VL_DestroySurface
#define TEST_CLOSE V_CloseVerite
#define TEST_SET_CALLBACK(buffer, callback) VL_SetCmdBufferCallBack((buffer), (void *) (callback))
#define TEST_CALLBACK_MATCH(buffer, callback) (VL_GetCmdBufferCallBack(buffer) == (void *) (callback))

static v_verite board;
static test_handle
open_board(void)
{
    return V_OpenVerite(&board, NULL) == V_OPEN_OK ? &board : NULL;
}

static v_surface *
make_surface(test_handle handle)
{
    return VL_CreateSurface(handle, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565, 4, 4);
}

static int
fill(test_buffer *buffer, v_surface *surface, v_u32 color)
{
    return VL_FillSurface(*buffer, surface, V_SURFACE_FRONT_BUFFER, 0, 0, 4, 4, color);
}

static int
read_pixel(test_handle handle, v_surface *surface, v_u32 *pixel)
{
    return VL_ReadSurface(handle, surface, V_SURFACE_FRONT_BUFFER, 0, 0, 1, 1, 2, &pixel);
}
#else
#include <openrredline/redline.h>

typedef v_handle test_handle;
typedef v_cmdbuffer test_buffer;
#define TEST_CALLBACK __cdecl
#define TEST_QUEUE_OVERFLOW VL_ADDTOCMDLIST_FAILED
#define TEST_RECORD_SUCCESS VL_SUCCESS
#define TEST_RECORD_BUSY VL_ADDTOCMDLIST_FAILED
#define TEST_BAD_SUBMISSION V_CANNOT_ISSUE_COMMANDS
#define TEST_SMALL_BUFFER 4
#define TEST_CREATE_BUFFER V_CreateCmdBuffer
#define TEST_DESTROY_BUFFER V_DestroyCmdBuffer
#define TEST_RESET V_ResetCmdBuffer
#define TEST_QUERY V_QueryCmdBuffer
#define TEST_ASYNC V_IssueCmdBufferAsync
#define TEST_ISSUE V_IssueCmdBuffer
#define TEST_INSTALL(buffer, surface) VL_InstallDstBuffer(&(buffer), (surface))
#define TEST_TRIANGLE(buffer, x0, y0, x1, y1, x2, y2) VL_TriangleFill(&(buffer), x0, y0, x1, y1, x2, y2)
#define TEST_COLOR(buffer, color) VL_SetFGColorARGB(&(buffer), color)
#define TEST_INIT(buffer) VL_ContextInit(&(buffer))
#define TEST_DESTROY_SURFACE(handle, surface) V_DestroyBufferGroup((handle), (surface)->buffer_group)
#define TEST_CLOSE V_DestroyVerite
#define TEST_SET_CALLBACK V_SetCmdBufferCallBack
#define TEST_CALLBACK_MATCH(buffer, callback) (V_GetCmdBufferCallBack(buffer) == (callback))

static test_handle
open_board(void)
{
    test_handle handle = NULL;
    return VL_OpenVerite(NULL, &handle) == VL_SUCCESS ? handle : NULL;
}

static v_surface *
make_surface(test_handle handle)
{
    v_surface *surface = NULL;
    return VL_CreateSurface(handle, &surface, 0, 1, V_PIXFMT_565, 4, 4) == VL_SUCCESS
           ? surface : NULL;
}

static int
fill(test_buffer *buffer, v_surface *surface, v_u32 color)
{
    return VL_FillBuffer(buffer, surface, 0, 0, 0, 4, 4, color);
}

static int
read_pixel(test_handle handle, v_surface *surface, v_u32 *pixel)
{
    return V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, 1, 1, 2, pixel);
}
#endif

#define CHECK(number, condition) do { if (!(condition)) return (number); } while (0)

static test_buffer callback_buffer;
static v_surface *callback_surface;
static unsigned callback_calls;

static test_buffer TEST_CALLBACK
rotate_buffer(test_handle handle, test_buffer buffer)
{
    ++callback_calls;
    if (TEST_DESTROY_BUFFER(buffer) != V_CMDBUFFER_INUSE
        || TEST_DESTROY_SURFACE(handle, callback_surface) != V_CMDBUFFER_INUSE
        || TEST_CLOSE(handle) != V_CMDBUFFER_INUSE
        || TEST_ASYNC(handle, buffer) != V_SUCCESS)
        return NULL;
    return callback_buffer;
}

static unsigned
exercise(void)
{
    test_handle handle = open_board();
    test_buffer first, second, small, original;
    v_surface *surface;
    v_u32 pixel = 0;

    CHECK(1, handle != NULL);
    first = TEST_CREATE_BUFFER(handle, 0, 0);
    second = TEST_CREATE_BUFFER(handle, 0, 0);
    small = TEST_CREATE_BUFFER(handle, 0, TEST_SMALL_BUFFER);
    surface = make_surface(handle);
    CHECK(2, first && second && small && surface);
    CHECK(3, TEST_QUERY(handle, first) == V_CMDBUFFER_AVAIL);
    CHECK(4, TEST_INSTALL(first, surface) == TEST_RECORD_SUCCESS);
    CHECK(5, fill(&first, surface, 0x001f) == TEST_RECORD_SUCCESS);
    CHECK(6, TEST_ASYNC(handle, first) == V_SUCCESS);
    CHECK(7, TEST_ISSUE(handle, first) == V_CMDBUFFER_INUSE);
    CHECK(8, TEST_ASYNC(handle, first) == V_CMDBUFFER_INUSE);
    CHECK(9, fill(&first, surface, 0xffff) == TEST_RECORD_BUSY);
    TEST_RESET(first);
    CHECK(10, TEST_DESTROY_BUFFER(first) == V_CMDBUFFER_INUSE);
    CHECK(11, TEST_DESTROY_SURFACE(handle, surface) == V_CMDBUFFER_INUSE);
    CHECK(12, TEST_COLOR(second, 0xff00ff00ul) == TEST_RECORD_SUCCESS);
    CHECK(13, TEST_TRIANGLE(second, 0, 0, 3ul << 16, 0, 0, 3ul << 16) == TEST_RECORD_SUCCESS);
    CHECK(14, TEST_ASYNC(handle, second) == V_SUCCESS);
    CHECK(15, TEST_QUERY(handle, second) == V_CMDBUFFER_INUSE);
    CHECK(16, TEST_QUERY(handle, first) == V_CMDBUFFER_AVAIL);
    CHECK(39, TEST_DESTROY_SURFACE(handle, surface) == V_CMDBUFFER_INUSE);
    CHECK(17, TEST_QUERY(handle, second) == V_CMDBUFFER_AVAIL);
    CHECK(18, read_pixel(handle, surface, &pixel) == V_SUCCESS && (pixel & 0xffffu) == 0x07e0);

    CHECK(19, TEST_INIT(first) == TEST_RECORD_SUCCESS);
    CHECK(20, TEST_TRIANGLE(first, 0, 0, 3ul << 16, 0, 0, 3ul << 16) == TEST_RECORD_SUCCESS);
    CHECK(21, TEST_ASYNC(handle, first) == V_SUCCESS);
    CHECK(22, TEST_QUERY(handle, first) == TEST_BAD_SUBMISSION);
    CHECK(23, TEST_QUERY(handle, first) == TEST_BAD_SUBMISSION);
    TEST_RESET(first);
    CHECK(24, TEST_QUERY(handle, first) == V_CMDBUFFER_AVAIL);

    CHECK(25, fill(&small, surface, 0xf800) == TEST_RECORD_SUCCESS);
    CHECK(26, fill(&small, surface, 0x001f) == TEST_QUEUE_OVERFLOW);
    callback_buffer = second;
    callback_surface = surface;
    TEST_SET_CALLBACK(small, rotate_buffer);
    CHECK(27, TEST_CALLBACK_MATCH(small, rotate_buffer));
    original = small;
    CHECK(28, fill(&small, surface, 0x001f) == TEST_RECORD_SUCCESS);
#ifdef __WATCOMC__
    CHECK(29, callback_calls == 1 && small == original);
#else
    CHECK(29, callback_calls == 1 && small == second);
#endif
    CHECK(30, TEST_DESTROY_BUFFER(original) == V_CMDBUFFER_INUSE);
    CHECK(31, TEST_ISSUE(handle, second) == V_SUCCESS);
    CHECK(32, read_pixel(handle, surface, &pixel) == V_SUCCESS && (pixel & 0xffffu) == 0x001f);
    TEST_SET_CALLBACK(original, NULL);
    CHECK(33, TEST_CALLBACK_MATCH(original, NULL));

    CHECK(34, fill(&first, surface, 0xffff) == TEST_RECORD_SUCCESS);
    CHECK(35, TEST_ASYNC(handle, first) == V_SUCCESS);
    CHECK(36, read_pixel(handle, surface, &pixel) == V_SUCCESS && (pixel & 0xffffu) == 0xffff);
    CHECK(37, TEST_QUERY(handle, first) == V_CMDBUFFER_AVAIL);
    CHECK(38, TEST_CLOSE(handle) == V_SUCCESS);
    return 0;
}

#ifdef __WATCOMC__
int
main(void)
{
    unsigned result = exercise();
    if (result)
        printf("OpenSpeedy3D asynchronous submission failed at check %u.\n", result);
    else
        puts("OpenSpeedy3D asynchronous submission and callback passed.");
    return (int) result;
}
#else
void WINAPI
openrredline_async_entry(void)
{
    unsigned result = exercise();
    DWORD written;
    char name[MAX_PATH];
    static const char success[] = "OpenRRedline asynchronous submission and callback passed.\r\n";

    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), success, sizeof(success) - 1, &written, NULL);
    written = GetEnvironmentVariableA("OPENSDK_WIN95_RESULT", name, sizeof(name));
    if (written && written < sizeof(name)) {
        char status = (char) result;
        HANDLE file = CreateFileA(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            WriteFile(file, &status, 1, &written, NULL);
            CloseHandle(file);
        }
    }
    ExitProcess(result);
}
#endif
