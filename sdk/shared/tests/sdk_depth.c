/* SPDX-License-Identifier: MIT */
#include <stddef.h>

#ifdef __WATCOMC__
#include <stdio.h>
#include <vlib/vlib.h>
#else
#include <openrredline/redline.h>
#endif

#include "depth_pixels.h"

typedef char xyuvq_size[sizeof(v_xyuvq) == 20 ? 1 : -1];
typedef char xyzuvq_size[sizeof(v_xyzuvq) == 24 ? 1 : -1];
typedef char xyzuvq_z_offset[offsetof(v_xyzuvq, z) == 8 ? 1 : -1];
typedef char xyzuvq_q_offset[offsetof(v_xyzuvq, q) == 20 ? 1 : -1];

#define FIX(i) ((i) * 65536L)
#define Q_ONE 16777216UL
#define Z_MIDDLE (65535UL * 32768UL)

static union {
    v_u32 alignment;
    v_u16 pixels[SCENE_HEIGHT][SCENE_WIDTH];
} readback;
static union {
    v_u32 alignment;
    v_u16 pixels[SCENE_TEX_SIDE][SCENE_TEX_SIDE];
} texture;

struct fixture {
#ifdef __WATCOMC__
    v_verite board;
    v_cmdbuffer *commands;
#else
    v_handle board;
    v_cmdbuffer commands;
#endif
    v_surface *target;
    v_surface *source;
};

#ifdef __WATCOMC__
#define SDK_SUCCESS V_SUCCESS
#define SDK_COMMAND(f) ((f)->commands)
#define SDK_FILL VL_FillSurface
#define COLOR_PLANE V_SURFACE_FRONT_BUFFER
#define DEPTH_PLANE V_SURFACE_Z_BUFFER
static int
setup(struct fixture *f)
{
    if (V_OpenVerite(&f->board, NULL) != V_OPEN_OK)
        return 0;
    f->commands = VL_CreateCmdBuffer(&f->board, 0, 0);
    f->target = VL_CreateSurface(&f->board, COLOR_PLANE | DEPTH_PLANE, V_PIXFMT_565,
                                 SCENE_WIDTH, SCENE_HEIGHT);
    f->source = VL_CreateSurface(&f->board, COLOR_PLANE, V_PIXFMT_565, SCENE_TEX_SIDE, SCENE_TEX_SIDE);
    return f->commands && f->target && f->source
           && VL_LoadSurface(f->commands, f->source, COLOR_PLANE, sizeof(texture.pixels[0]),
                             SCENE_TEX_SIDE, SCENE_TEX_SIDE, &texture.alignment) == SDK_SUCCESS;
}

static void
close_fixture(struct fixture *f)
{
    if (f->board.software)
        V_CloseVerite(&f->board);
}

static int
submit(struct fixture *f)
{
    return VL_IssueCmdBuffer(&f->board, f->commands) == SDK_SUCCESS;
}

static int
read_pixels(struct fixture *f, int plane)
{
    v_u32 *pixels = &readback.alignment;

    return VL_ReadSurface(&f->board, f->target, plane, 0, 0, SCENE_WIDTH, SCENE_HEIGHT,
                          sizeof(readback.pixels[0]), &pixels) == SDK_SUCCESS;
}

static int
draw(struct fixture *f, v_u32 type, unsigned stride, v_u32 *vertices)
{
    (void) stride;
    return VL_Triangle(f->commands, type, vertices) == SDK_SUCCESS;
}

static int
save_pixels(const char *path)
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
#define DEPTH_PLANE 1
static int
setup(struct fixture *f)
{
    if (VL_OpenVerite(NULL, &f->board) != SDK_SUCCESS)
        return 0;
    f->commands = V_CreateCmdBuffer(f->board, 0, 0);
    return f->commands
        && VL_CreateSurface(f->board, &f->target, V_SURFACE_Z_BUFFER, 2, V_PIXFMT_565,
                            SCENE_WIDTH, SCENE_HEIGHT) == SDK_SUCCESS
        && VL_CreateSurface(f->board, &f->source, 0, 1, V_PIXFMT_565,
                            SCENE_TEX_SIDE, SCENE_TEX_SIDE) == SDK_SUCCESS
        && VL_LoadBuffer(&f->commands, f->source, 0, sizeof(texture.pixels[0]),
                         SCENE_TEX_SIDE, SCENE_TEX_SIDE, NULL, &texture.alignment) == SDK_SUCCESS;
}

static void
close_fixture(struct fixture *f)
{
    if (f->board)
        VL_CloseVerite(f->board);
}

static int
submit(struct fixture *f)
{
    return V_IssueCmdBuffer(f->board, f->commands) == V_SUCCESS;
}

static int
read_pixels(struct fixture *f, int plane)
{
    return V_ReadBuffer(f->board, f->target->buffer_group, plane, 0, 0, SCENE_WIDTH, SCENE_HEIGHT,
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
save_pixels(const char *path)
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
draw_textured(struct fixture *f, int affine)
{
    v_xyzuvq vertices[] = {
        { FIX(18), FIX(16), 65535UL * 16384UL, SCENE_UV_OFFSET, SCENE_UV_OFFSET, Q_ONE },
        { FIX(82), FIX(16), 65535UL * 49152UL, SCENE_UV_OFFSET + FIX(2), SCENE_UV_OFFSET, Q_ONE / 4 },
        { FIX(18), FIX(80), 65535UL * 16384UL, SCENE_UV_OFFSET, SCENE_UV_OFFSET + FIX(2), Q_ONE / 2 }
    };

    if (affine)
        vertices[1].q = vertices[2].q = Q_ONE;
    return VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_REPLACE) == SDK_SUCCESS
           && draw(f, V_FIFO_XYZUVQ, sizeof(vertices[0]), (v_u32 *) vertices);
}

static int
draw_solid(struct fixture *f, unsigned write)
{
    v_xyuvq vertices[] = {
        { FIX(36), FIX(24), 0, 0, Q_ONE },
        { FIX(100), FIX(56), 0, 0, Q_ONE },
        { FIX(36), FIX(88), 0, 0, Q_ONE }
    };

    return VL_SetSrcFunc(SDK_COMMAND(f), V_SRCFUNC_NOTEXTURE) == SDK_SUCCESS
           && VL_SetFGColorARGB(SDK_COMMAND(f), 0xffffa000UL) == SDK_SUCCESS
           && VL_SetZBufWrMode(SDK_COMMAND(f), write) == SDK_SUCCESS
           && VL_SetZ(SDK_COMMAND(f), Z_MIDDLE) == SDK_SUCCESS
           && draw(f, V_FIFO_XYUVQ, sizeof(vertices[0]), (v_u32 *) vertices);
}

static int
verify_plane(struct fixture *f, enum scene_pass pass, int plane, const char *path)
{
    int x, y;

    if (!read_pixels(f, plane))
        return 0;
    for (y = 0; y < SCENE_HEIGHT; ++y)
        for (x = 0; x < SCENE_WIDTH; ++x) {
            unsigned short expected = plane == DEPTH_PLANE ? scene_expected_depth(pass, x, y)
                                                           : scene_expected_color(pass, x, y);
            if (readback.pixels[y][x] != expected)
                return 0;
        }
    return !path || save_pixels(path);
}

static int
check_scene(struct fixture *f, enum scene_pass pass, int reverse, unsigned write,
            const char *color_name, const char *depth_name)
{
    enum scene_pass depth_pass = pass == SCENE_COMPOSITE && !write ? SCENE_PERSPECTIVE : pass;

    return SDK_FILL(SDK_COMMAND(f), f->target, COLOR_PLANE, 0, 0, SCENE_WIDTH,
                    SCENE_HEIGHT, SCENE_BACKGROUND) == SDK_SUCCESS
           && SDK_FILL(SDK_COMMAND(f), f->target, DEPTH_PLANE, 0, 0, SCENE_WIDTH,
                       SCENE_HEIGHT, SCENE_FAR_Z) == SDK_SUCCESS
           && (!reverse || draw_solid(f, write))
           && VL_SetZBufWrMode(SDK_COMMAND(f), V_ZBUFWRMODE_ENABLE) == SDK_SUCCESS
           && draw_textured(f, pass == SCENE_AFFINE)
           && (pass != SCENE_COMPOSITE || reverse || draw_solid(f, write))
           && submit(f)
           && verify_plane(f, pass, COLOR_PLANE, color_name)
           && verify_plane(f, depth_pass, DEPTH_PLANE, depth_name);
}

static int
run_probe(void)
{
    struct fixture f = { 0 };
    unsigned x, y;
    int result = 1;

    for (y = 0; y < SCENE_TEX_SIDE; ++y)
        for (x = 0; x < SCENE_TEX_SIDE; ++x)
            texture.pixels[y][x] = scene_texel(x, y);
    if (!setup(&f))
        goto cleanup;

    result = 2;
    if (VL_VertexSize(V_FIFO_XYUVQ) != sizeof(v_xyuvq)
        || VL_VertexSize(V_FIFO_XYZUVQ) != sizeof(v_xyzuvq)
        || VL_InstallDstBuffer(SDK_COMMAND(&f), f.target) != SDK_SUCCESS
        || VL_InstallTextureMap(SDK_COMMAND(&f), f.source) != SDK_SUCCESS
        || VL_InstallZBuffer(SDK_COMMAND(&f), f.target) != SDK_SUCCESS
        || VL_SetZBufMode(SDK_COMMAND(&f), V_ZBUFMODE_LT) != SDK_SUCCESS)
        goto cleanup;

    result = 3;
    if (!check_scene(&f, SCENE_AFFINE, 0, 1, "AFFINE.RAW", "AFFINE.Z16"))
        goto cleanup;
    result = 4;
    if (!check_scene(&f, SCENE_PERSPECTIVE, 0, 1, "PERSP.RAW", "PERSP.Z16"))
        goto cleanup;
    result = 5;
    if (!check_scene(&f, SCENE_COMPOSITE, 0, 0, NULL, NULL))
        goto cleanup;
    result = 6;
    if (!check_scene(&f, SCENE_COMPOSITE, 0, 1, "OCCLUDE.RAW", "OCCLUDE.Z16"))
        goto cleanup;
    result = 7;
    if (!check_scene(&f, SCENE_COMPOSITE, 1, 1, NULL, NULL))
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
        printf("OpenSpeedy3D perspective and depth probe failed at pass %d\n", result);
    else
        puts("OpenSpeedy3D perspective and Z16 passed");
    return result;
}
#else
void WINAPI
openrredline_depth_entry(void)
{
    int result = run_probe();
    static const char message[] = "OpenRRedline perspective and Z16 passed.\r\n";
    DWORD written;

    if (!result)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), message, sizeof(message) - 1, &written, NULL);
    ExitProcess((UINT) result);
}
#endif
