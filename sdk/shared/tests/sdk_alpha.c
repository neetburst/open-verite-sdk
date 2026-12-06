/* SPDX-License-Identifier: MIT */
#include <stddef.h>

#ifdef __WATCOMC__
#include <stdio.h>
#include <vlib/vlib.h>
#else
#include <openrredline/redline.h>
#endif

#include "alpha_pixels.h"

typedef char kaxyzuvq_size[sizeof(v_kaxyzuvq) == 32 ? 1 : -1];
typedef char kaxyzuvq_a_offset[offsetof(v_kaxyzuvq, a) == 4 ? 1 : -1];
typedef char kaxyzuvq_q_offset[offsetof(v_kaxyzuvq, q) == 28 ? 1 : -1];

#define FIX(i) ((i) * 65536L)

static union {
    v_u32 alignment;
    v_u16 pixels[ALPHA_HEIGHT][ALPHA_WIDTH];
} readback;
static union {
    v_u32 alignment;
    v_u16 pixels[ALPHA_TEX_SIDE][ALPHA_TEX_SIDE];
} upload;

struct fixture {
#ifdef __WATCOMC__
    v_verite board;
    v_cmdbuffer *commands;
#else
    v_handle board;
    v_cmdbuffer commands;
#endif
    v_surface *target, *gradient, *cutout;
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
upload_texture(struct fixture *f, v_surface *surface)
{
    return VL_LoadSurface(f->commands, surface, COLOR_PLANE, sizeof(upload.pixels[0]),
                          ALPHA_TEX_SIDE, ALPHA_TEX_SIDE, &upload.alignment) == SDK_SUCCESS;
}

static int
submit(struct fixture *f)
{
    return VL_IssueCmdBuffer(&f->board, f->commands) == SDK_SUCCESS;
}

static int
read_pixels(struct fixture *f, v_surface *surface, unsigned width, unsigned height)
{
    v_u32 *pixels = &readback.alignment;

    return VL_ReadSurface(&f->board, surface, COLOR_PLANE, 0, 0, width, height,
                          sizeof(readback.pixels[0]), &pixels) == SDK_SUCCESS;
}

static int
draw(struct fixture *f, v_u32 type, unsigned stride, v_u32 *vertices)
{
    (void) stride;
    return VL_Triangle(f->commands, type, vertices) == SDK_SUCCESS;
}

static int
snapshot(const char *path)
{
    FILE *file = fopen(path, "wb");
    size_t written;

    if (!file)
        return 0;
    written = fwrite(readback.pixels, 1, sizeof(readback.pixels), file);
    return fclose(file) == 0 && written == sizeof(readback.pixels);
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
upload_texture(struct fixture *f, v_surface *surface)
{
    return VL_LoadBuffer(&f->commands, surface, 0, sizeof(upload.pixels[0]), ALPHA_TEX_SIDE,
                         ALPHA_TEX_SIDE, NULL, &upload.alignment) == SDK_SUCCESS;
}

static int
submit(struct fixture *f)
{
    return V_IssueCmdBuffer(f->board, f->commands) == V_SUCCESS;
}

static int
read_pixels(struct fixture *f, v_surface *surface, unsigned width, unsigned height)
{
    return V_ReadBuffer(f->board, surface->buffer_group, 0, 0, 0, width, height,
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
snapshot(const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD written = 0;
    BOOL ok;

    if (file == INVALID_HANDLE_VALUE)
        return 0;
    ok = WriteFile(file, readback.pixels, sizeof(readback.pixels), &written, NULL);
    return CloseHandle(file) && ok && written == sizeof(readback.pixels);
}
#endif

static int
install_texture_data(struct fixture *f, v_surface *surface, int mask)
{
    unsigned x, y;

    for (y = 0; y < ALPHA_TEX_SIDE; ++y)
        for (x = 0; x < ALPHA_TEX_SIDE; ++x)
            upload.pixels[y][x] = alpha_texel(x, y, mask);
    return upload_texture(f, surface);
}

static int
draw_scene(struct fixture *f, enum alpha_pass pass)
{
    v_xyuv panel[] = {
        { FIX(ALPHA_LEFT), FIX(ALPHA_TOP), 0, 0 },
        { FIX(ALPHA_RIGHT), FIX(ALPHA_TOP), FIX(1), 0 },
        { FIX(ALPHA_LEFT), FIX(ALPHA_BOTTOM), 0, FIX(1) },
        { FIX(ALPHA_LEFT), FIX(ALPHA_BOTTOM), 0, FIX(1) },
        { FIX(ALPHA_RIGHT), FIX(ALPHA_TOP), FIX(1), 0 },
        { FIX(ALPHA_RIGHT), FIX(ALPHA_BOTTOM), FIX(1), FIX(1) }
    };
    v_kaxyzuvq layer[] = {
        { ALPHA_LAYER_RGB, FIX(48), FIX(40), FIX(32), 0, 0, 0, 16777216UL },
        { ALPHA_LAYER_RGB, FIX(208), FIX(104), FIX(32), 0, 0, 0, 16777216UL },
        { ALPHA_LAYER_RGB, FIX(112), FIX(40), FIX(96), 0, 0, 0, 16777216UL }
    };
    int x, y;
    v_surface *source = pass == ALPHA_MASK ? f->cutout : f->gradient;

    for (y = 0; y < ALPHA_HEIGHT; y += 16)
        for (x = 0; x < ALPHA_WIDTH; x += 16)
            if (SDK_FILL(SDK_COMMAND(f), f->target, COLOR_PLANE, x, y, 16, 16,
                         alpha_background(x, y)) != SDK_SUCCESS)
                return 0;
    if (VL_InstallTextureMap(SDK_COMMAND(f), source) != SDK_SUCCESS
        || VL_SetSrcFunc(SDK_COMMAND(f), pass == ALPHA_MODULATE ? V_SRCFUNC_MODULATE : V_SRCFUNC_REPLACE)
               != SDK_SUCCESS
        || VL_SetBlendEnable(SDK_COMMAND(f), pass == ALPHA_OPAQUE ? V_BLEND_DISABLE : V_BLEND_ENABLE)
               != SDK_SUCCESS)
        return 0;
    if (pass == ALPHA_MODULATE
        && (VL_SetFGColorARGB(SDK_COMMAND(f), 0xff000000UL | ALPHA_TINT) != SDK_SUCCESS
            || VL_SetA(SDK_COMMAND(f), FIX(128)) != SDK_SUCCESS))
        return 0;
    if (!draw(f, V_FIFO_XYUV, sizeof(panel[0]), (v_u32 *) panel)
        || !draw(f, V_FIFO_XYUV, sizeof(panel[0]), (v_u32 *) (panel + 3)))
        return 0;
    if (pass == ALPHA_LAYERS
        && (VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_NOTEXTURE) != SDK_SUCCESS
            || !draw(f, V_FIFO_KAXYZUVQ, sizeof(layer[0]), (v_u32 *) layer)))
        return 0;
    return submit(f);
}

static int
check_scene(struct fixture *f, enum alpha_pass pass, const char *path)
{
    int x, y;

    if (!draw_scene(f, pass) || !read_pixels(f, f->target, ALPHA_WIDTH, ALPHA_HEIGHT))
        return 0;
    for (y = 0; y < ALPHA_HEIGHT; ++y)
        for (x = 0; x < ALPHA_WIDTH; ++x)
            if (readback.pixels[y][x] != alpha_expected(pass, x, y))
                return 0;
    return snapshot(path);
}

static int
check_packed_targets(struct fixture *f)
{
    v_surface *argb4444 = make_surface(f, 4, 4, V_PIXFMT_4444);
    v_surface *argb1555 = make_surface(f, 4, 4, V_PIXFMT_1555);

    if (!argb4444 || !argb1555 || VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_NOTEXTURE) != SDK_SUCCESS
        || VL_SetBlendSrcFunc(SDK_COMMAND(f), V_BLENDDSTALPHA) != SDK_SUCCESS
        || VL_SetBlendDstFunc(SDK_COMMAND(f), V_BLEND0) != SDK_SUCCESS
        || VL_SetFGColorARGB(SDK_COMMAND(f), 0xffff00ffUL) != SDK_SUCCESS
        || VL_InstallDstBuffer(SDK_COMMAND(f), argb4444) != SDK_SUCCESS
        || SDK_FILL(SDK_COMMAND(f), argb4444, COLOR_PLANE, 0, 0, 4, 4, 0x5000) != SDK_SUCCESS
        || VL_TriangleFill(SDK_COMMAND(f), 0, 0, FIX(4), 0, 0, FIX(4)) != SDK_SUCCESS
        || !submit(f) || !read_pixels(f, argb4444, 4, 4)
        || readback.pixels[0][0] != 0x5505 || readback.pixels[3][3] != 0x5000)
        return 0;

    return VL_InstallDstBuffer(SDK_COMMAND(f), argb1555) == SDK_SUCCESS
           && SDK_FILL(SDK_COMMAND(f), argb1555, COLOR_PLANE, 0, 0, 4, 4, 0x8000) == SDK_SUCCESS
           && VL_SetFGColorARGB(SDK_COMMAND(f), 0x40f840ffUL) == SDK_SUCCESS
           && VL_TriangleFill(SDK_COMMAND(f), 0, 0, FIX(4), 0, 0, FIX(4)) == SDK_SUCCESS
           && submit(f) && read_pixels(f, argb1555, 4, 4)
           && readback.pixels[0][0] == 0x7d1f && readback.pixels[3][3] == 0x8000;
}

static int
check_decal(struct fixture *f)
{
    v_xyuv vertices[] = {
        { 0, 0, 6144, 34816 },
        { FIX(8), 0, 6144, 34816 },
        { 0, FIX(8), 6144, 34816 }
    };
    unsigned texel = alpha_texel(1, 8, 0);
    unsigned a = (texel >> 12) * 17;
    unsigned red = over_channel(((texel >> 8) & 15u) * 17, 0, a);
    unsigned green = over_channel(((texel >> 4) & 15u) * 17, 0, a);
    unsigned blue = over_channel((texel & 15u) * 17, 255, a);
    unsigned short clear = alpha_background(0, 0);

    return VL_InstallDstBuffer(SDK_COMMAND(f), f->target) == SDK_SUCCESS
           && VL_InstallTextureMap(SDK_COMMAND(f), f->gradient) == SDK_SUCCESS
           && VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_DECAL) == SDK_SUCCESS
           && VL_SetBlendSrcFunc(SDK_COMMAND(f), V_BLENDSRCALPHA) == SDK_SUCCESS
           && VL_SetBlendDstFunc(SDK_COMMAND(f), V_BLENDSRCALPHAINV) == SDK_SUCCESS
           && VL_SetFGColorARGB(SDK_COMMAND(f), 0x800000ffUL) == SDK_SUCCESS
           && SDK_FILL(SDK_COMMAND(f), f->target, COLOR_PLANE, 0, 0, 8, 8, clear) == SDK_SUCCESS
           && draw(f, V_FIFO_XYUV, sizeof(vertices[0]), (v_u32 *) vertices)
           && submit(f) && read_pixels(f, f->target, 8, 8)
           && readback.pixels[0][0] == source_over(clear, red, green, blue, 128)
           && readback.pixels[7][7] == clear;
}

static int
run_probe(void)
{
    struct fixture f = { 0 };
    int result = 1;

    if (!open_fixture(&f))
        goto cleanup;
    f.target = make_surface(&f, ALPHA_WIDTH, ALPHA_HEIGHT, V_PIXFMT_565);
    f.gradient = make_surface(&f, ALPHA_TEX_SIDE, ALPHA_TEX_SIDE, V_PIXFMT_4444);
    f.cutout = make_surface(&f, ALPHA_TEX_SIDE, ALPHA_TEX_SIDE, V_PIXFMT_1555);
    if (!f.target || !f.gradient || !f.cutout
        || !install_texture_data(&f, f.gradient, 0) || !install_texture_data(&f, f.cutout, 1))
        goto cleanup;
    result = 2;
    if (VL_VertexSize(V_FIFO_KAXYZUVQ) != sizeof(v_kaxyzuvq)
        || VL_InstallDstBuffer(SDK_COMMAND(&f), f.target) != SDK_SUCCESS
        || VL_SetBlendSrcFunc(SDK_COMMAND(&f), V_BLENDSRCALPHA) != SDK_SUCCESS
        || VL_SetBlendDstFunc(SDK_COMMAND(&f), V_BLENDSRCALPHAINV) != SDK_SUCCESS)
        goto cleanup;
    result = 3;
    if (!check_scene(&f, ALPHA_OPAQUE, "OPAQUE.RAW"))
        goto cleanup;
    result = 4;
    if (!check_scene(&f, ALPHA_GRADIENT, "ALPHA4.RAW"))
        goto cleanup;
    result = 5;
    if (!check_scene(&f, ALPHA_MASK, "MASK1.RAW"))
        goto cleanup;
    result = 6;
    if (!check_scene(&f, ALPHA_LAYERS, "LAYERS.RAW"))
        goto cleanup;
    result = 7;
    if (!check_scene(&f, ALPHA_MODULATE, "MODULATE.RAW"))
        goto cleanup;
    result = 8;
    if (!check_packed_targets(&f))
        goto cleanup;
    result = 9;
    if (!check_decal(&f))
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
        printf("OpenSpeedy3D alpha probe failed at pass %d\n", result);
    else
        puts("OpenSpeedy3D alpha blending passed");
    return result;
}
#else
void WINAPI
openrredline_alpha_entry(void)
{
    int result = run_probe();
    static const char message[] = "OpenRRedline alpha blending passed.\r\n";
    DWORD written;

    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    ExitProcess((UINT) result);
}
#endif
