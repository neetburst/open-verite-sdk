/* SPDX-License-Identifier: MIT */
#include <stddef.h>

#include <openrredline/redline.h>

#include "../../shared/tests/triangle_pixels.h"

enum {
    WIDTH = 12, HEIGHT = 12, READ_PITCH = 16,
    CLEAR_PIXEL = 0x001f, PADDING_PIXEL = 0xd7b5
};

#define XY(pixel) ((pixel) * 65536L)

typedef char surface_size_is_64[sizeof(v_surface) == 64 ? 1 : -1];
typedef char group_offset_is_60[offsetof(v_surface, buffer_group) == 60 ? 1 : -1];

union readback {
    v_u32 alignment;
    v_u16 pixels[HEIGHT][READ_PITCH];
};

static void
say(DWORD stream, const char *message, DWORD length)
{
    DWORD written;
    WriteFile(GetStdHandle(stream), message, length, &written, NULL);
}

#define SAY(stream, message) say(stream, message, sizeof(message) - 1)

static int
check_pixels(v_handle handle, const v_surface *surface, enum test_frame frame)
{
    union readback result;
    unsigned x, y;
    v_error status;

    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < READ_PITCH; ++x)
            result.pixels[y][x] = PADDING_PIXEL;
    }

    status = V_ReadBuffer(handle, surface->buffer_group, 0, 0, 0, WIDTH, HEIGHT,
                          sizeof(result.pixels[0]), &result.alignment);
    if (status != V_SUCCESS)
        return 0;
    for (y = 0; y < HEIGHT; ++y) {
        for (x = 0; x < READ_PITCH; ++x) {
            v_u16 expected = x >= WIDTH ? PADDING_PIXEL : expected_pixel(frame, (int) x, (int) y);
            if (result.pixels[y][x] != expected)
                return 0;
        }
    }
    return 1;
}

static int
check_primitives(v_handle handle, v_cmdbuffer *buffer, v_surface *surface)
{
    v_xy strip[] = { { XY(2), XY(2) }, { XY(10), XY(2) },
                     { XY(2), XY(10) }, { XY(9000), XY(10) } };
    v_kfxy fan[] = {
        { 0xff00ff, 0, XY(2), XY(2) }, { 0xff00ff, 0, XY(10), XY(2) },
        { 0xff00ff, 0, XY(10), XY(10) }, { 0xff00ff, 0, XY(2), XY(10) }
    };
    v_kxy red   = { 0xff0000, XY(2), XY(2) };
    v_kxy blue  = { 0x0000ff, XY(2), XY(10) };
    v_kxy green = { 0x00ff00, XY(10), XY(2) };

    if (VL_VertexSize(V_FIFO_XY) != 8 || VL_VertexSize(V_FIFO_KFXY) != 16
        || VL_VertexSize(V_FIFO_KXYZ) != 16 || VL_VertexSize(V_FIFO_KXY) != 12
        || VL_VertexSize(0xffffffffUL) != 0)
        return 0;

    if (VL_FillBuffer(buffer, surface, 0, 0, 0, WIDTH, HEIGHT, CLEAR_PIXEL) != VL_SUCCESS
        || VL_Tristrip(buffer, V_FIFO_XY, 2, (v_u32 *) strip) != VL_PARAM_ERROR
        || V_IssueCmdBuffer(handle, *buffer) != V_SUCCESS
        || !check_pixels(handle, surface, FRAME_BLUE))
        return 0;

    strip[3].x = XY(10);
    if (VL_SetFGColorARGB(buffer, 0xffffff00UL) != VL_SUCCESS
        || VL_Tristrip(buffer, V_FIFO_XY, 2, (v_u32 *) strip) != VL_SUCCESS)
        return 0;
    strip[0].x = XY(9);
    if (V_IssueCmdBuffer(handle, *buffer) != V_SUCCESS
        || !check_pixels(handle, surface, FRAME_STRIP))
        return 0;

    if (VL_Trifan(buffer, V_FIFO_KFXY, 4, (v_u32 *) fan) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, *buffer) != V_SUCCESS
        || !check_pixels(handle, surface, FRAME_FAN))
        return 0;

    if (VL_FillBuffer(buffer, surface, 0, 0, 0, WIDTH, HEIGHT, CLEAR_PIXEL) != VL_SUCCESS
        || VL_Triangle(buffer, V_FIFO_KXY, (v_u32 *) &red, (v_u32 *) &blue,
                       (v_u32 *) &green) != VL_SUCCESS
        || V_IssueCmdBuffer(handle, *buffer) != V_SUCCESS)
        return 0;
    return check_pixels(handle, surface, FRAME_GOURAUD);
}

static int
run_triangle(void)
{
    v_handle handle;
    v_surface *surface = NULL;
    v_cmdbuffer buffer = NULL;
    int result = 1;

    if (VL_OpenVerite(NULL, &handle) != VL_SUCCESS)
        return result;
    buffer = V_CreateCmdBuffer(handle, 0, 0);
    if (!buffer || VL_CreateSurface(handle, &surface, 0, 1, V_PIXFMT_565, WIDTH, HEIGHT) != VL_SUCCESS)
        goto cleanup;

    result = 2;
    if (surface->width != WIDTH || surface->height != HEIGHT || surface->pixel_fmt != V_PIXFMT_565
        || surface->num_buffers != 1 || surface->memsize != WIDTH * HEIGHT * sizeof(v_u16)
        || V_GetBufferLinebytes(surface->buffer_group, 0) != WIDTH * sizeof(v_u16))
        goto cleanup;

    result = 3;
    if (VL_ContextInit(&buffer) != VL_SUCCESS
        || VL_InstallDstBuffer(&buffer, surface) != VL_SUCCESS
        || VL_FillBuffer(&buffer, surface, 0, 0, 0, WIDTH, HEIGHT, CLEAR_PIXEL) != VL_SUCCESS
        || VL_SetFGColorARGB(&buffer, 0xffff0000UL) != VL_SUCCESS
        || VL_TriangleFill(&buffer, 2UL << 16, 2UL << 16, 10UL << 16, 2UL << 16,
                           2UL << 16, 10UL << 16) != VL_SUCCESS)
        goto cleanup;

    result = 4;
    if (V_DestroyBufferGroup(handle, surface->buffer_group) != V_CMDBUFFER_INUSE)
        goto cleanup;
    if (!check_pixels(handle, surface, FRAME_ZERO))
        goto cleanup;

    result = 5;
    if (V_IssueCmdBuffer(handle, buffer) != V_SUCCESS || !check_pixels(handle, surface, FRAME_RED_TRIANGLE))
        goto cleanup;

    result = 6;
    if (VL_FillBuffer(&buffer, surface, 0, 0, 0, WIDTH, HEIGHT, 0) != VL_SUCCESS)
        goto cleanup;
    V_ResetCmdBuffer(buffer);
    if (V_IssueCmdBuffer(handle, buffer) != V_SUCCESS || !check_pixels(handle, surface, FRAME_RED_TRIANGLE))
        goto cleanup;

    result = 8;
    if (!check_primitives(handle, &buffer, surface))
        goto cleanup;

    result = 0;
cleanup:
    if (buffer && V_DestroyCmdBuffer(buffer) != V_SUCCESS && result == 0)
        result = 7;
    if (surface && VL_DestroySurface(handle, surface) != VL_SUCCESS && result == 0)
        result = 7;
    if (VL_CloseVerite(handle) != VL_SUCCESS && result == 0)
        result = 7;
    return result;
}

void WINAPI
openrredline_triangle_entry(void)
{
    int result = run_triangle();

    switch (result) {
        case 0:
            SAY(STD_OUTPUT_HANDLE, "OpenRRedline RGB565 triangle and primitives smoke passed.\r\n");
            break;
        case 1:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle could not create its context or buffers.\r\n");
            break;
        case 2:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle found an unexpected surface layout.\r\n");
            break;
        case 3:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle could not queue the frame.\r\n");
            break;
        case 4:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle queue changed pixels or released a live surface.\r\n");
            break;
        case 5:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle submission or framebuffer comparison failed.\r\n");
            break;
        case 6:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle reset did not discard the pending clear.\r\n");
            break;
        case 8:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle strip, fan or Gouraud check failed.\r\n");
            break;
        default:
            SAY(STD_ERROR_HANDLE, "OpenRRedline triangle failed to release its resources.\r\n");
            break;
    }
    ExitProcess((UINT) result);
}
