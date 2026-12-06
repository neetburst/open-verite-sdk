/* SPDX-License-Identifier: MIT */
#include <conio.h>
#include <i86.h>
#include <string.h>

#include "platform.h"

enum { VGA_WIDTH = 320, VGA_HEIGHT = 200, VGA_MODE = 0x13 };

/* A VGA aperture and DAC belong to the DOS process's one physical display. */
static v_verite *owner;
static unsigned short aperture;
static unsigned short old_vbe_mode;
static v_u32 display_width, display_height;
static unsigned display_flags;

enum {
    DISPLAY_SWAP_RB = 1,
    DISPLAY_VIDEO = 4,
    DISPLAY_PALETTE = 8
};

static unsigned
pixel_bytes(v_u32 format)
{
    switch (format) {
        case V_PIXFMT_332:
        case V_PIXFMT_8I:
        case V_PIXFMT_8A:
            return 1;
        case V_PIXFMT_565:
        case V_PIXFMT_4444:
        case V_PIXFMT_1555:
            return 2;
    }
    return 0;
}

static unsigned
vga_mode(void)
{
    union REGS regs = {0};

    regs.h.ah = 0x0f;
    int386(0x10, &regs, &regs);
    return regs.h.al & 0x7f;
}

static void
set_vga_mode(unsigned mode)
{
    union REGS regs = {0};

    regs.h.al = (unsigned char)mode;
    int386(0x10, &regs, &regs);
}

static void
set_vga_video(int enabled)
{
    int saved_index = inp(0x3c4);
    int clock;

    outp(0x3c4, 1);
    clock = inp(0x3c5);
    outp(0x3c5, enabled ? clock & ~0x20 : clock | 0x20);
    outp(0x3c4, saved_index);
}

static unsigned short
vbe_mode(void)
{
    union REGS regs = {0};

    regs.w.ax = 0x4f03;
    int386(0x10, &regs, &regs);
    return regs.w.ax == 0x004f && (regs.w.bx & 0x3fff) >= 0x100 ? regs.w.bx : 0;
}

static int
acquire_display(v_verite *verite)
{
    union REGS regs = {0};

    if (!aperture) {
        regs.w.ax = 0x0002;
        regs.w.bx = 0xa000;
        int386(0x31, &regs, &regs);
        if (regs.x.cflag || !regs.w.ax)
            return 0;
        aperture = regs.w.ax;
    }
    old_vbe_mode = vbe_mode();
    verite->vgaMode = (v_u16)vga_mode();
    owner = verite;
    set_vga_mode(VGA_MODE);
    if (vga_mode() != VGA_MODE) {
        openspeedy_restore_video(verite);
        return 0;
    }
    display_flags = DISPLAY_VIDEO | DISPLAY_PALETTE;
    return 1;
}

void
openspeedy_restore_video(v_verite *verite)
{
    union REGS regs = {0};

    if (owner != verite)
        return;
    owner = NULL;
    if (old_vbe_mode) {
        regs.w.ax = 0x4f02;
        regs.w.bx = old_vbe_mode & 0x7fff;
        int386(0x10, &regs, &regs);
        if (regs.w.ax == 0x004f)
            return;
    }
    set_vga_mode(verite->vgaMode);
}

int
V_Frame(v_verite *verite, v_frame_control *control, v_frame_timing *timing)
{
    v_u32 flags;

    if (!verite || !verite->software || (!control && !timing) || (owner && owner != verite)
        || (control && control->StereoscopicEn && control->Stereoscopic))
        return -1;
    if (timing) {
        unsigned bpp = pixel_bytes(timing->ScrnFmt);
        if (!bpp || !timing->Width || !timing->Height || timing->Width > 4096
            || timing->Height > 4096 || timing->Linebytes < timing->Width * bpp)
            return -1;
        if (!owner && !acquire_display(verite))
            return -1;
        display_width = timing->Width;
        display_height = timing->Height;
    } else if (!owner) {
        return -1;
    }
    if (control) {
        flags = (control->VidSwapRBEn ? DISPLAY_SWAP_RB : 0)
            | (control->VideoEnableEn ? DISPLAY_VIDEO : 0)
            | (control->PaletteEnableEn ? DISPLAY_PALETTE : 0);
        display_flags = (display_flags & ~flags) | (flags & ((control->VidSwapRB ? DISPLAY_SWAP_RB : 0)
            | (control->VideoEnable ? DISPLAY_VIDEO : 0) | (control->PaletteEnable ? DISPLAY_PALETTE : 0)));
        if (flags & DISPLAY_VIDEO)
            set_vga_video((display_flags & DISPLAY_VIDEO) != 0);
    }
    return 0;
}

static void
vga_palette(v_u32 format, const v_u32 *palette)
{
    unsigned i;

    outp(0x3c8, 0);
    for (i = 0; i < 256; ++i) {
        if (palette) {
            unsigned red = (unsigned) (palette[i] >> 18) & 63;
            unsigned blue = (unsigned) (palette[i] >> 2) & 63;
            outp(0x3c9, display_flags & DISPLAY_SWAP_RB ? blue : red);
            outp(0x3c9, (int) (palette[i] >> 10) & 63);
            outp(0x3c9, display_flags & DISPLAY_SWAP_RB ? red : blue);
        } else if (format == V_PIXFMT_8A) {
            outp(0x3c9, i >> 2);
            outp(0x3c9, i >> 2);
            outp(0x3c9, i >> 2);
        } else {
            outp(0x3c9, (int) ((i >> 5) * 9));
            outp(0x3c9, (int) (((i >> 2) & 7) * 9));
            outp(0x3c9, (int) ((i & 3) * 21));
        }
    }
}

static unsigned char
rgb332(unsigned pixel, v_u32 format)
{
    unsigned r, g, b, swap;

    switch (format) {
        case V_PIXFMT_332:
            if (!(display_flags & DISPLAY_SWAP_RB))
                return (unsigned char)pixel;
            r = pixel >> 5;
            g = (pixel >> 2) & 7;
            b = pixel & 3;
            b = (b << 1) | (b >> 1);
            break;
        case V_PIXFMT_565:
            r = pixel >> 13;
            g = (pixel >> 8) & 7;
            b = (pixel >> 2) & 7;
            break;
        case V_PIXFMT_1555:
            r = (pixel >> 12) & 7;
            g = (pixel >> 7) & 7;
            b = (pixel >> 2) & 7;
            break;
        case V_PIXFMT_4444:
            r = (pixel >> 9) & 7;
            g = (pixel >> 5) & 7;
            b = (pixel >> 1) & 7;
            break;
        default:
            return (unsigned char)pixel;
    }
    if (display_flags & DISPLAY_SWAP_RB) {
        swap = r;
        r = b;
        b = swap;
    }
    return (unsigned char)((r << 5) | (g << 2) | (b >> 1));
}

int
openspeedy_present(v_verite *verite, v_u32 width, v_u32 height, const v_u16 *pixels,
                   v_u32 format, const v_u32 *palette)
{
    unsigned bpp = pixel_bytes(format);
    unsigned x, y;
    v_u32 shown_width, shown_height;
    unsigned char line[VGA_WIDTH];

    if (!pixels || !width || !height || !bpp || width > 4096 || height > 4096)
        return V_PARAM_ERROR;
    if (!owner) {
        v_frame_timing timing;
        timing.Width = width;
        timing.Height = height;
        timing.Linebytes = width * bpp;
        timing.RefreshRate = 0;
        timing.ScrnFmt = format;
        if (V_Frame(verite, NULL, &timing) < 0)
            return V_NOT_IMPLEMENTED;
    }
    if (owner != verite)
        return V_CMDBUFFER_INUSE;
    shown_width = display_width < width ? display_width : width;
    shown_height = display_height < height ? display_height : height;
    if (format != V_PIXFMT_8I || !(display_flags & DISPLAY_PALETTE))
        palette = NULL;
    vga_palette(format, palette);
    for (y = 0; y < VGA_HEIGHT; ++y) {
        const v_u16 *row = pixels + (y * shown_height / VGA_HEIGHT) * width;
        for (x = 0; x < VGA_WIDTH; ++x)
            line[x] = rgb332(row[x * shown_width / VGA_WIDTH], format);
        _fmemcpy(MK_FP(aperture, y * VGA_WIDTH), line, sizeof(line));
    }
    return V_SUCCESS;
}
