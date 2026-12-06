/* SPDX-License-Identifier: MIT */
#ifdef __WATCOMC__
#include <stdio.h>
#include <vlib/vlib.h>
#else
#include <openrredline/redline.h>
#endif

#define WIDTH 8
#define HEIGHT 8
#define FIX(i) ((i) * 65536L)
#define BLUE 0x001fu
#define RED 0xf800u

static union {
    v_u32 alignment;
    v_u16 pixels[HEIGHT][WIDTH];
} readback;
static union {
    v_u32 alignment;
    v_u16 pixels[4];
    v_u8 bytes[8];
} upload;

struct fixture {
#ifdef __WATCOMC__
    v_verite board;
    v_cmdbuffer *commands;
#else
    v_handle board;
    v_cmdbuffer commands;
#endif
    v_surface *target, *texture;
};

#ifdef __WATCOMC__
#define SDK_SUCCESS V_SUCCESS
#define SDK_COMMAND(f) ((f)->commands)
#define SDK_FILL VL_FillSurface
#define COLOR_PLANE V_SURFACE_FRONT_BUFFER
static int
open_fixture(struct fixture *f)
{
    if (V_OpenVerite(&f->board, NULL) != V_OPEN_OK)
        return 0;
    f->commands = VL_CreateCmdBuffer(&f->board, 0, 0);
    return f->commands != NULL;
}

static void
close_fixture(struct fixture *f)
{
    if (f->board.software)
        V_CloseVerite(&f->board);
}

static v_surface *
make_surface(struct fixture *f, unsigned width, unsigned height, unsigned format)
{
    return VL_CreateSurface(&f->board, COLOR_PLANE, format, width, height);
}

static int
upload_texture(struct fixture *f, unsigned pitch)
{
    return VL_LoadSurface(f->commands, f->texture, COLOR_PLANE, pitch, 2, 2, &upload.alignment) == SDK_SUCCESS;
}

static int
read_texture(struct fixture *f)
{
    v_u32 *pixels = &readback.alignment;

    return f->texture->linebytes == 2
           && VL_ReadSurface(&f->board, f->texture, COLOR_PLANE, 0, 0, 2, 2, 2, &pixels) == SDK_SUCCESS;
}

static int
submit(struct fixture *f)
{
    v_u32 *pixels = &readback.alignment;

    return VL_IssueCmdBuffer(&f->board, f->commands) == SDK_SUCCESS
           && VL_ReadSurface(&f->board, f->target, COLOR_PLANE, 0, 0, WIDTH, HEIGHT,
                             sizeof(readback.pixels[0]), &pixels) == SDK_SUCCESS;
}

static int
draw(struct fixture *f, v_u32 type, unsigned stride, v_u32 *vertices)
{
    (void) stride;
    return VL_Triangle(f->commands, type, vertices) == SDK_SUCCESS;
}

static int
copy(struct fixture *f, unsigned alu, unsigned dst_x, unsigned width, unsigned src_x)
{
    return VL_CopySurface(f->commands, f->target, alu, COLOR_PLANE, dst_x, 0, width, 1, src_x, 0)
           == SDK_SUCCESS;
}
#else
#define SDK_SUCCESS VL_SUCCESS
#define SDK_COMMAND(f) (&(f)->commands)
#define SDK_FILL VL_FillBuffer
#define COLOR_PLANE 0
static int
open_fixture(struct fixture *f)
{
    if (VL_OpenVerite(NULL, &f->board) != SDK_SUCCESS)
        return 0;
    f->commands = V_CreateCmdBuffer(f->board, 0, 0);
    return f->commands != NULL;
}

static void
close_fixture(struct fixture *f)
{
    if (f->board)
        VL_CloseVerite(f->board);
}

static v_surface *
make_surface(struct fixture *f, unsigned width, unsigned height, unsigned format)
{
    v_surface *surface;

    if (VL_CreateSurface(f->board, &surface, 0, 1, format, width, height) != SDK_SUCCESS)
        return NULL;
    return surface;
}

static int
upload_texture(struct fixture *f, unsigned pitch)
{
    return VL_LoadBuffer(&f->commands, f->texture, 0, pitch, 2, 2, NULL, &upload.alignment) == SDK_SUCCESS;
}

static int
read_texture(struct fixture *f)
{
    return V_GetBufferLinebytes(f->texture->buffer_group, 0) == 2
           && V_ReadBuffer(f->board, f->texture->buffer_group, 0, 0, 0, 2, 2, 2,
                           &readback.alignment) == V_SUCCESS;
}

static int
submit(struct fixture *f)
{
    return V_IssueCmdBuffer(f->board, f->commands) == V_SUCCESS
           && V_ReadBuffer(f->board, f->target->buffer_group, 0, 0, 0, WIDTH, HEIGHT,
                           sizeof(readback.pixels[0]), &readback.alignment) == V_SUCCESS;
}

static int
draw(struct fixture *f, v_u32 type, unsigned stride, v_u32 *vertices)
{
    unsigned char *bytes = (unsigned char *) vertices;

    return VL_Triangle(&f->commands, type, vertices, (v_u32 *) (bytes + stride),
                       (v_u32 *) (bytes + 2 * stride)) == SDK_SUCCESS;
}

static int
copy(struct fixture *f, unsigned alu, unsigned dst_x, unsigned width, unsigned src_x)
{
    return VL_CopyBuffer(&f->commands, f->target, COLOR_PLANE, alu, dst_x, 0, width, 1, src_x, 0)
           == SDK_SUCCESS;
}
#endif

static int
clear(struct fixture *f, v_u16 pixel)
{
    return SDK_FILL(SDK_COMMAND(f), f->target, COLOR_PLANE, 0, 0, WIDTH, HEIGHT, pixel) == SDK_SUCCESS;
}

static int
scene(struct fixture *f, v_u16 pixel)
{
    return VL_ContextInit(SDK_COMMAND(f)) == SDK_SUCCESS
           && VL_InstallDstBuffer(SDK_COMMAND(f), f->target) == SDK_SUCCESS
           && clear(f, pixel);
}

static int
flat(struct fixture *f)
{
    return VL_TriangleFill(SDK_COMMAND(f), 0, 0, FIX(WIDTH), 0, 0, FIX(HEIGHT)) == SDK_SUCCESS;
}

static int
test_scissor(struct fixture *f)
{
    unsigned x, y;

    if (!scene(f, BLUE)
        || VL_SetFGColorARGB(SDK_COMMAND(f), 0xffff0000UL) != SDK_SUCCESS
        || VL_SetScissorX(SDK_COMMAND(f), V_SCISSORX(2, 6)) != SDK_SUCCESS
        || VL_SetScissorY(SDK_COMMAND(f), V_SCISSORY(1, 5)) != SDK_SUCCESS
        || !flat(f)
        || VL_TriangleFill(SDK_COMMAND(f), FIX(WIDTH), 0, FIX(WIDTH), FIX(HEIGHT),
                           0, FIX(HEIGHT)) != SDK_SUCCESS
        || !submit(f))
        return 0;

    for (y = 0; y < HEIGHT; ++y)
        for (x = 0; x < WIDTH; ++x)
            if (readback.pixels[y][x] != (x >= 2 && x < 6 && y >= 1 && y < 5 ? RED : BLUE))
                return 0;
    return scene(f, BLUE)
           && VL_SetFGColorARGB(SDK_COMMAND(f), 0xffff0000UL) == SDK_SUCCESS
           && flat(f) && submit(f) && readback.pixels[0][0] == RED;
}

static int
test_fog_and_dither(struct fixture *f)
{
    v_kfxy vertices[] = {
        { 0xff0000, FIX(255), 0, 0 },
        { 0xff0000, 0, FIX(WIDTH), 0 },
        { 0xff0000, FIX(255), 0, FIX(HEIGHT) }
    };

    if (!scene(f, BLUE)
        || VL_SetFGColorARGB(SDK_COMMAND(f), 0xffff0000UL) != SDK_SUCCESS
        || VL_SetFogEnable(SDK_COMMAND(f), V_FOG_ENABLE) != SDK_SUCCESS
        || VL_SetFogColorRGB(SDK_COMMAND(f), 0xffu) != SDK_SUCCESS
        || VL_SetF(SDK_COMMAND(f), FIX(128)) != SDK_SUCCESS
        || !flat(f) || !submit(f) || readback.pixels[0][0] != 0x800fu
        || !draw(f, V_FIFO_KFXY, sizeof(vertices[0]), (v_u32 *) vertices)
        || !submit(f) || readback.pixels[0][0] != 0xe802u || readback.pixels[0][6] != 0x281au)
        return 0;

    return scene(f, BLUE)
           && VL_SetFGColorARGB(SDK_COMMAND(f), 0xff040000UL) == SDK_SUCCESS
           && VL_SetDitherEnable(SDK_COMMAND(f), V_DITHER_ENABLE) == SDK_SUCCESS
           && flat(f) && submit(f)
           && readback.pixels[0][0] == 0 && readback.pixels[0][1] == 0x0800u
           && VL_SetDitherOffset(SDK_COMMAND(f), V_DITHEROFFSET(1, 0)) == SDK_SUCCESS
           && flat(f) && submit(f)
           && readback.pixels[0][0] == 0x0800u && readback.pixels[0][1] == 0;
}

static int
draw_quad_sample(struct fixture *f)
{
    v_xyuv vertices[] = {
        { 0, 0, FIX(1) / 4, FIX(1) / 4 },
        { FIX(WIDTH), 0, FIX(1) / 4, FIX(1) / 4 },
        { 0, FIX(HEIGHT), FIX(1) / 4, FIX(1) / 4 }
    };

    return draw(f, V_FIFO_XYUV, sizeof(vertices[0]), (v_u32 *) vertices);
}

static int
test_filter_and_key(struct fixture *f)
{
    upload.pixels[0] = RED;
    upload.pixels[1] = 0x07e0;
    upload.pixels[2] = BLUE;
    upload.pixels[3] = 0xffff;
    if (!scene(f, BLUE) || !upload_texture(f, 4)
        || VL_InstallTextureMap(SDK_COMMAND(f), f->texture) != SDK_SUCCESS
        || VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_REPLACE) != SDK_SUCCESS
        || !draw_quad_sample(f) || !submit(f) || readback.pixels[0][0] != RED
        || VL_SetSrcFilter(SDK_COMMAND(f), V_SRCFILTER_BILINEAR) != SDK_SUCCESS
        || !draw_quad_sample(f) || !submit(f) || readback.pixels[0][0] != 0x8410u)
        return 0;

    return clear(f, BLUE)
           && VL_SetSrcFilter(SDK_COMMAND(f), V_SRCFILTER_POINT) == SDK_SUCCESS
           && VL_SetSurfaceChromaKey(f->texture, V_CHROMAKEY_ENABLE) == SDK_SUCCESS
           && VL_SetSurfaceChromaColor(f->texture, RED) == SDK_SUCCESS
           && VL_SetSurfaceChromaMask(f->texture, 0xffffu) == SDK_SUCCESS
           && VL_InstallTextureMap(SDK_COMMAND(f), f->texture) == SDK_SUCCESS
           && VL_SetSurfaceChromaKey(f->texture, V_CHROMAKEY_DISABLE) == SDK_SUCCESS
           && VL_SetTranspReject(SDK_COMMAND(f), 1) == SDK_SUCCESS
           && VL_SetAlphaThreshold(SDK_COMMAND(f), 0) == SDK_SUCCESS
           && draw_quad_sample(f) && submit(f) && readback.pixels[0][0] == BLUE
           && VL_InstallTextureMap(SDK_COMMAND(f), f->texture) == SDK_SUCCESS
           && draw_quad_sample(f) && submit(f) && readback.pixels[0][0] == RED;
}

static int
test_small_formats(struct fixture *f)
{
    f->texture = make_surface(f, 2, 2, V_PIXFMT_332);
    upload.bytes[0] = 0xe0;
    upload.bytes[1] = 0x1c;
    upload.bytes[3] = 0x03;
    upload.bytes[4] = 0xff;
    if (!f->texture || !scene(f, BLUE) || !upload_texture(f, 3)
        || VL_InstallTextureMap(SDK_COMMAND(f), f->texture) != SDK_SUCCESS
        || VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_REPLACE) != SDK_SUCCESS
        || !draw_quad_sample(f) || !submit(f) || readback.pixels[0][0] != RED
        || !read_texture(f) || readback.pixels[0][0] != 0x1ce0u
        || readback.pixels[0][1] != 0xff03u)
        return 0;

    f->texture = make_surface(f, 2, 2, V_PIXFMT_8A);
    upload.bytes[0] = 128;
    upload.bytes[1] = 0;
    upload.bytes[3] = 255;
    upload.bytes[4] = 1;
    return f->texture && scene(f, BLUE) && upload_texture(f, 3)
           && VL_InstallTextureMap(SDK_COMMAND(f), f->texture) == SDK_SUCCESS
           && VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_REPLACE) == SDK_SUCCESS
           && VL_SetBlendEnable(SDK_COMMAND(f), V_BLEND_ENABLE) == SDK_SUCCESS
           && VL_SetBlendSrcFunc(SDK_COMMAND(f), V_BLENDSRCALPHA) == SDK_SUCCESS
           && VL_SetBlendDstFunc(SDK_COMMAND(f), V_BLENDSRCALPHAINV) == SDK_SUCCESS
           && draw_quad_sample(f) && submit(f) && readback.pixels[0][0] == 0x841fu
           && read_texture(f) && readback.pixels[0][0] == 128 && readback.pixels[0][1] == 0x01ffu;
}

static int
test_blit(struct fixture *f)
{
    unsigned x;

    if (!scene(f, BLUE))
        return 0;
    for (x = 0; x < WIDTH; ++x)
        if (SDK_FILL(SDK_COMMAND(f), f->target, COLOR_PLANE, x, 0, 1, 1, 100 + x) != SDK_SUCCESS)
            return 0;
    if (!copy(f, V_ALUMODE_SRC, 1, WIDTH, 0) || !submit(f) || readback.pixels[0][0] != 100)
        return 0;

    for (x = 1; x < WIDTH; ++x)
        if (readback.pixels[0][x] != 99 + x)
            return 0;

    return copy(f, V_ALUMODE_SRC_XOR_DST, 5, 1, 5) && submit(f)
           && readback.pixels[0][5] == 0 && readback.pixels[0][6] == 105;
}

static int
run_probe(void)
{
    struct fixture f = { 0 };
    int result = 1;

    if (!open_fixture(&f))
        goto cleanup;
    f.target = make_surface(&f, WIDTH, HEIGHT, V_PIXFMT_565);
    f.texture = make_surface(&f, 2, 2, V_PIXFMT_565);
    if (!f.target || !f.texture)
        goto cleanup;
    result = 2;
    if (!test_scissor(&f))
        goto cleanup;
    result = 3;
    if (!test_fog_and_dither(&f))
        goto cleanup;
    result = 4;
    if (!test_filter_and_key(&f))
        goto cleanup;
    result = 5;
    if (!test_blit(&f))
        goto cleanup;
    result = 6;
    if (!test_small_formats(&f))
        goto cleanup;
    result = 0;

cleanup:
    close_fixture(&f);
    return result;
}

#ifdef __WATCOMC__
int
main(void)
{
    int result = run_probe();

    if (result)
        printf("OpenSpeedy3D graphics effects failed at pass %d\n", result);
    else
        puts("OpenSpeedy3D graphics effects passed.");
    return result;
}
#else
void WINAPI
openrredline_effects_entry(void)
{
    int result = run_probe();
    static const char message[] = "OpenRRedline graphics effects passed.\r\n";
    DWORD written;

    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    ExitProcess((UINT) result);
}
#endif
