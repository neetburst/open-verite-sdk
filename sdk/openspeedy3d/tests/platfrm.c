/* SPDX-License-Identifier: MIT */
#include <i86.h>
#include <conio.h>
#include <stdio.h>
#include <string.h>

#include "../src/platform.h"

enum { SIZE = 16, COLOR_BITS = 16 };

#define FP(value) ((v_u32)(value) * 65536ul)
#define RAW_XY(opcode) (0x10000ul | (opcode))
#define PACK_XY(x, y) (((v_u32)(x) << 16) | (y))

static int
active_mode(void)
{
    union REGS regs = {0};
    regs.h.ah = 0x0f;
    int386(0x10, &regs, &regs);
    return regs.h.al & 0x7f;
}

static int
read_vga_pixel(void)
{
    union REGS regs = {0};
    const unsigned char __far *pixels;
    regs.w.ax = 0x0002;
    regs.w.bx = 0xa000;
    int386(0x31, &regs, &regs);
    if (regs.x.cflag || !regs.w.ax)
        return -1;
    pixels = MK_FP(regs.w.ax, 0);
    return pixels[0];
}

static int
vga_blanked(void)
{
    int saved_index = inp(0x3c4);
    int blanked;

    outp(0x3c4, 1);
    blanked = inp(0x3c5) & 0x20;
    outp(0x3c4, saved_index);
    return blanked;
}

static void
dma_list(v_dmalist_entry list[2], v_u32 *packets, unsigned count)
{
    list[0].addr = packets;
    list[0].length = count * sizeof(*packets);
    list[1].addr = NULL;
    list[1].length = 0x80000000UL;
}

static int
probe_geometry(v_verite *verite)
{
    v_surface *surface = VL_CreateSurface(verite, V_SURFACE_FRONT_BUFFER | V_SURFACE_BACK_BUFFER,
                                          V_PIXFMT_565, 8, 8);
    v_surface *texture = VL_CreateSurface(verite, V_SURFACE_FRONT_BUFFER, V_PIXFMT_4I_565, 2, 2);
    v_cmdbuffer *upload = VL_CreateCmdBuffer(verite, 2, 64);
    v_dmalist_entry list[2];
    v_u32 packets[] = {
        2, 0x1004, 0, 0x1006, V_PIXFMT_565, 0x143b, 0, 0x1000, 0,
        0x3013, 0xffff0000ul, 31, 0, PACK_XY(8, 8),
        0x3013, 0xff00ff00ul, 18, PACK_XY(1, 0), PACK_XY(4, 0),
        0x3013, 0xff0000fful, RAW_XY(23), FP(2), FP(2), FP(4), FP(4),
        0x3013, 0xfffffffful, RAW_XY(21), FP(1), FP(6), FP(5), 0,
        0x3013, 0xffffff00ul, RAW_XY(15), FP(7), FP(7),
        RAW_XY(16), 0, FP(1), FP(2), FP(1),
        30, PACK_XY(0, 7), PACK_XY(1, 1), PACK_XY(7, 7),
        0x3013, 0xff00ff00ul, 0x1014, 0xffffff00ul, 0x1008, 5,
        0x1050, 3, 0x1851, 1, 0x18d2, 1, 31, PACK_XY(0, 5), PACK_XY(4, 1),
        0x5a3c0023ul, 0xa5c31697ul, 42, 34, 0x07030022ul, 8
    };
    v_u32 controls[] = { RAW_XY(17), 2, 0, 0, FP(1), 0 };
    v_u32 unsupported[] = { 32 };
    v_u32 indexed[] = {
        0x4000, 0, 0, 0x10001ul, FP(2), FP(2),
        0x7020, 0x0000f800ul, 0x07e00000ul, 0, 0, 0, 0, 0, 0,
        0x1231, 1, 0x2000ful, FP(1), FP(1), 0, 0,
        0x2000ful, FP(2), FP(1), FP(1) / 2, 0, 0x1231, 0
    };
    v_u32 indices = 0x00001212ul;
    v_u32 pixels[32], *readback = pixels;
    const v_u16 *words = (const v_u16 *)pixels;
    v_u32 replies[2];

    if (!surface || !texture || !upload)
        return 16;
    packets[2] = surface->back_buf_addr;
    packets[6] = surface->stride;
    packets[8] = surface->back_buf_addr;
    dma_list(list, packets, sizeof(packets) / sizeof(*packets));
    if (V_IssueCommandsFIFO(verite, list, list + 1) ||
        V_ReadData(verite, replies, sizeof(replies), V_WORD_FIFO_PORT) != sizeof(replies) ||
        replies[0] != 0 || replies[1] != 0xfffffffful)
        return 17;

    dma_list(list, controls, sizeof(controls) / sizeof(*controls));
    if (V_IssueCommandsFIFO(verite, list, list + 1) != V_INVALID_CMDLENGTH)
        return 18;
    dma_list(list, unsupported, sizeof(unsupported) / sizeof(*unsupported));
    if (V_IssueCommandsFIFO(verite, list, list + 1) != V_NOT_IMPLEMENTED)
        return 18;

    if (VL_ReadSurface(verite, surface, V_SURFACE_BACK_BUFFER, 0, 0, 8, 8, 16, &readback) ||
        words[0] != 0xf800 || words[1] != 0x07e0 || words[3] != 0x07e0 || words[4] != 0xf800 ||
        words[8] != 0xffe0 || words[10] != 0xffe0 || words[11] != 0xf800 ||
        words[3 * 8 + 3] != 0x001f || words[4 * 8 + 4] != 0x001f || words[3 * 8 + 5] != 0xf800 ||
        words[5 * 8] != 0x07e0 || words[5 * 8 + 1] != 0xffe0 || words[5 * 8 + 2] != 0x07e0 ||
        words[5 * 8 + 3] != 0xffe0 || words[5 * 8 + 4] != 0xf800 ||
        words[6 * 8] != 0xf800 || words[6 * 8 + 1] != 0xffff || words[6 * 8 + 4] != 0xffff ||
        words[6 * 8 + 5] != 0xf800 || words[7 * 8] != 0xffe0 || words[7 * 8 + 7] != 0xffe0)
        return 19;
    if (VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, 8, 8, 16, &readback) ||
        words[0] != 0 || words[7 * 8 + 7] != 0)
        return 20;

    if (VL_FIFO_LoadSurface(upload, texture, V_SURFACE_FRONT_BUFFER, 1, 2, 2, &indices) ||
        VL_IssueCmdBuffer(verite, upload) || VL_DestroyCmdBuffer(upload))
        return 24;
    indexed[1] = texture->front_buf_addr;
    indexed[2] = texture->stride;
    dma_list(list, indexed, sizeof(indexed) / sizeof(*indexed));
    if (V_IssueCommandsFIFO(verite, list, list + 1) ||
        VL_ReadSurface(verite, surface, V_SURFACE_BACK_BUFFER, 0, 0, 8, 8, 16, &readback) ||
        words[9] != 0xf800 || words[10] != 0x07e0 ||
        VL_DestroySurface(verite, texture) || VL_DestroySurface(verite, surface))
        return 24;
    return 0;
}

static int
probe_dma_snapshot(v_verite *verite, v_surface *surface)
{
    v_memory *head = VL_AllocLockedMem(verite, 2 * sizeof(v_dmalist_entry));
    v_memory *tail = VL_AllocLockedMem(verite, 4 * sizeof(v_dmalist_entry));
    v_memory *commands = VL_AllocLockedMem(verite, 8 * sizeof(v_u32));
    v_dmalist_entry *first, *last;
    v_u32 *words, replies[2], address = surface->front_buf_addr + 2 * (SIZE * 2 + 8);
    v_u32 *readback = replies;
    v_physaddr data_bus, final_bus;
    FILE *dump;
    char first_word[12];
    int valid_dump;

    if (!head || !tail || !commands)
        return 21;
    first = (v_dmalist_entry *)head->v_addr;
    last = (v_dmalist_entry *)tail->v_addr;
    words = commands->v_addr;
    final_bus = tail->p_addr[0] + 3 * sizeof(*last);
    data_bus = commands->p_addr[0];

    words[0] = 9;
    words[1] = address;
    words[2] = 8;
    words[3] = 0x78563412ul; /* Byte-lane input emits board word 0x12345678. */
    words[4] = 0xbc9af0deul; /* Other-lane input emits board word 0x9abcdef0. */
    words[5] = 0x000b0000ul;
    words[6] = (address << 16) | (address >> 16);
    words[7] = 0x00080000ul;
    first[0].addr = (v_u32 *)data_bus;
    first[0].length = 12 | V_WORD_FIFO_PORT;
    first[1].addr = (v_u32 *)0xfffffff0ul;
    first[1].length = 0x80000000ul;
    last[0].addr = (v_u32 *)(data_bus + 12);
    last[0].length = 4 | V_BYTE_FIFO_PORT;
    last[1].addr = (v_u32 *)(data_bus + 16);
    last[1].length = 4 | V_OTHER_FIFO_PORT;
    last[2].addr = (v_u32 *)(data_bus + 20);
    last[2].length = 12 | V_SHORT_FIFO_PORT;
    last[3].addr = NULL;
    last[3].length = 0x80000000ul;
    if (V_IssueCommandsDMAAsync(verite, first, head->p_addr[0], last + 3, final_bus) != V_INVALID_CMDADDRESS ||
        VL_ParseSpd3dCmdsDMA(head->p_addr[0], NULL) != V_INVALID_CMDADDRESS)
        return 22;
    first[1].addr = (v_u32 *)tail->p_addr[0];
    dump = tmpfile();
    if (!dump)
        return 22;
    valid_dump = VL_ParseSpd3dCmdsDMA(head->p_addr[0], dump) == V_SUCCESS;
    rewind(dump);
    valid_dump = valid_dump && fgets(first_word, sizeof(first_word), dump) && !strcmp(first_word, "00000009\n");
    fclose(dump);
    if (!valid_dump || VL_ParseSpd3dCmdsDMA(head->p_addr[0], NULL) ||
        V_IssueCommandsDMAAsync(verite, first, head->p_addr[0], last + 3, final_bus))
        return 22;
    memset(first, 0, head->size_bytes);
    memset(last, 0, tail->size_bytes);
    memset(words, 0, commands->size_bytes);
    if (VL_FreeLockedMem(verite, commands) || VL_FreeLockedMem(verite, tail) || VL_FreeLockedMem(verite, head))
        return 22;
    if (V_ReadData(verite, replies, 4, V_BYTE_FIFO_PORT) != 4 || replies[0] != 0x78563412ul ||
        V_ReadData(verite, replies + 1, 4, V_OTHER_FIFO_PORT) != 4 || replies[1] != 0xbc9af0deul ||
        V_CurrentRequest(verite) != NULL)
        return 23;
    if (VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 8, 2, 4, 1, 8, &readback))
        return 23;
    return replies[0] == 0x56781234ul && replies[1] == 0xdef09abcul ? 0 : 23;
}

static int
probe_indexed_memory(v_verite *verite)
{
    v_surface *surface = VL_CreateSurface(verite, V_SURFACE_FRONT_BUFFER, V_PIXFMT_4I_565, 5, 3);
    v_dmalist_entry list[2];
    v_u32 linear[] = { 9, 0, 9, 0x12345f67ul, 0x89abcdeful, 0x15000000ul };
    v_u32 rectangle[] = { 10, 0, 3, 1, 3, 0xa1000000ul, 0xb2000000ul, 0xc3000000ul };
    v_u32 fill[] = { 13, 0, 3, 1, 3, 0xe7e7e7e7ul };
    v_u32 cross[] = { 9, 0, 2, 0xd5aa0000ul };
    v_u32 read[] = { 11, 0, 9, 12, 0, 3, 2, 3 };
    v_u32 overrun[] = { 9, 0, 2, 0xffee0000ul };
    v_u32 overlap[] = { 13, 0, 1, 2, 2, 0xf15f0000ul };
    v_u32 data[6], *output = data;

    if (!surface || surface->linebytes != 3)
        return 25;
    linear[1] = read[1] = surface->front_buf_addr;
    rectangle[1] = read[4] = linear[1] + 1;
    fill[1] = cross[1] = linear[1] + 2;
    overrun[1] = linear[1] + 8;
    overlap[1] = linear[1];

    dma_list(list, linear, sizeof(linear) / sizeof(*linear));
    if (V_IssueCommandsFIFO(verite, list, list + 1))
        return 25;
    dma_list(list, rectangle, sizeof(rectangle) / sizeof(*rectangle));
    if (V_IssueCommandsFIFO(verite, list, list + 1))
        return 26;
    dma_list(list, fill, sizeof(fill) / sizeof(*fill));
    if (V_IssueCommandsFIFO(verite, list, list + 1))
        return 26;
    dma_list(list, cross, sizeof(cross) / sizeof(*cross));
    if (V_IssueCommandsFIFO(verite, list, list + 1))
        return 26;
    dma_list(list, overrun, sizeof(overrun) / sizeof(*overrun));
    if (V_IssueCommandsFIFO(verite, list, list + 1) != V_PARAM_ERROR)
        return 26;
    dma_list(list, read, sizeof(read) / sizeof(*read));
    if (V_IssueCommandsFIFO(verite, list, list + 1) ||
        V_ReadData(verite, data, sizeof(data), V_BYTE_FIFO_PORT) != sizeof(data) ||
        data[0] != 0xaad0a112ul || data[1] != 0xc3cde0b2ul || data[2] != 0xe0 ||
        data[3] != 0xd0a1 || data[4] != 0xe0b2 || data[5] != 0xe0c3)
        return 27;

    memset(data, 0xa5, sizeof(data));
    if (VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, 5, 3, 4, &output) ||
        data[0] != 0xa5d0a112ul || data[1] != 0xa5e0b2aaul || data[2] != 0xa5e0c3cdul)
        return 28;
    dma_list(list, overlap, sizeof(overlap) / sizeof(*overlap));
    if (V_IssueCommandsFIFO(verite, list, list + 1) ||
        VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, 5, 1, 4, &output) ||
        data[0] != 0xa550f1f1ul || VL_DestroySurface(verite, surface))
        return 28;
    return 0;
}

static int
probe(v_verite *verite)
{
    v_u32 draw[] = { 0x1004, 0, 0x3013, 0xffff0000UL,
                   38, 0, 0, 7ul << 16, 0, 0, 7ul << 16, 8 };
    v_u32 green[] = { 0x3013, 0xff00ff00UL, 38, 0, 0, 7ul << 16, 0, 0, 7ul << 16, 8 };
    v_u32 blue[] = { 0x3013, 0xff0000ffUL, 38, 0, 0, 7ul << 16, 0, 0, 7ul << 16, 8 };
    v_u32 invalid[] = { 0x3013, 0xffffffffUL, 0x7f };
    v_u32 write[] = { 9, 0, 8 };
    v_u32 write_rect[] = { 10, 0, 2 * SIZE, 2, 2, 0xf8000000UL, 0x07e00000UL };
    v_u32 fill_rect[] = { 13, 0, 2 * SIZE, 2, 2, 0xffe0ffe0UL };
    v_u32 payload[] = { 0x07e0f800UL, 0x001fffffUL };
    v_u32 read[] = { 11, 0, 8, 12, 0, 2 * SIZE, 2, 2 };
    v_u32 show[] = { 4, 0, 6 };
    v_dmalist_entry pio[2], request_a[2], request_b[2], bad[2];
    v_dmalist_entry *dma;
    v_frame_timing timing = { SIZE, SIZE, 2 * SIZE, 0, V_PIXFMT_565 };
    v_frame_control control = {0};
    v_u16 pixels[SIZE * SIZE];
    v_u32 *readback = (v_u32 *)pixels;
    v_u32 replies[2];
    v_cmdbuffer *raw;
    v_u32 *fifo_words;
    v_surface *surface;
    v_memory *locked;
    v_memory host = {0};
    v_u32 dma_bytes = 5 * sizeof(*dma);
    v_physaddr bus;
    int result;

    if (V_Linebytes(NULL, V_Stride(NULL, 640)) != 640 ||
        V_Linebytes(NULL, V_Stride(NULL, 641)) != 704 || V_Stride(NULL, 6000) != 0)
        return 2;
    if (V_MemEndianGet(verite) != 0 || V_MemEndianSet(verite, 3) ||
        V_MemEndianGet(verite) != 3 || V_MemEndianSet(verite, 4) != V_PARAM_ERROR ||
        V_MemEndianGet(verite) != 3)
        return 3;
    host.v_addr = replies;
    host.size_bytes = sizeof(replies);
    if (v_GetPhysicalPages(verite, &host) != V_LOCK_PAGES_FAILED || host.p_addr)
        return 4;

    surface = VL_CreateSurface(verite, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565, SIZE, SIZE);
    if (!surface || !surface->front_buf_addr)
        return 5;
    draw[1] = surface->front_buf_addr;
    dma_list(pio, draw, sizeof(draw) / sizeof(draw[0]));
    dma_list(request_a, green, sizeof(green) / sizeof(green[0]));
    dma_list(request_b, blue, sizeof(blue) / sizeof(blue[0]));
    dma_list(bad, invalid, sizeof(invalid) / sizeof(invalid[0]));

    if (VL_ParseSpd3dCmdsFIFO((v_env_dmalist_entry *)pio, NULL) ||
        V_IssueCommandsFIFO(verite, pio, pio + 1) || V_ReadFifoStatus(verite) != 0x0120 ||
        V_ReadData(verite, replies, 4, V_WORD_FIFO_PORT) != 4 || replies[0] != 0xffffffffUL)
        return 6;
    if (V_IssueCommandsFIFO(verite, bad, bad + 1) != V_NOT_IMPLEMENTED ||
        VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, SIZE, SIZE, 2 * SIZE, &readback) ||
        pixels[SIZE + 1] != 0xf800 || pixels[SIZE * SIZE - 1] != 0)
        return 7;

    if (V_IssueCommandsDMAAsync(verite, request_a, 0, request_a + 1, 0) ||
        V_IssueCommandsDMAAsync(verite, request_b, 0, request_b + 1, 0) ||
        V_CurrentRequest(verite) != request_b || V_CurrentRequest(verite) != NULL ||
        V_ReadData(verite, replies, sizeof(replies), V_SHORT_FIFO_PORT) != sizeof(replies) ||
        replies[0] != 0xffffffffUL || replies[1] != 0xffffffffUL ||
        VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, SIZE, SIZE, 2 * SIZE, &readback) ||
        pixels[SIZE + 1] != 0x001f)
        return 8;

    locked = VL_AllocLockedMem(verite, dma_bytes + sizeof(write) + sizeof(payload));
    if (!locked || v_GetPhysicalPages(verite, locked))
        return 9;
    dma = (v_dmalist_entry *)locked->v_addr;
    bus = locked->p_addr[0];
    write[1] = surface->front_buf_addr + 2 * (12 * SIZE + SIZE - 2);
    memcpy((v_u8 *)dma + dma_bytes, write, sizeof(write));
    memcpy((v_u8 *)dma + dma_bytes + sizeof(write), payload, sizeof(payload));
    dma[0].addr = (v_u32 *)(bus + dma_bytes);
    dma[0].length = sizeof(write) | V_WORD_FIFO_PORT;
    dma[1].addr = (v_u32 *)bus;
    dma[1].length = 0x80000000UL;
    dma[2].addr = NULL;
    dma[2].length = 0;
    dma[3].addr = (v_u32 *)(bus + dma_bytes + sizeof(write));
    dma[3].length = sizeof(payload) | V_SHORT_FIFO_PORT;
    dma[4].addr = NULL;
    dma[4].length = 0x80000000UL;
    if (V_IssueCommandsDMA(verite, dma, bus, dma + 4, bus + 4 * sizeof(*dma)) != V_INVALID_CMDADDRESS)
        return 10;
    dma[1].addr = (v_u32 *)(bus + 3 * sizeof(*dma));
    if (V_IssueCommandsDMA(verite, dma, bus, dma + 4, bus + 4 * sizeof(*dma)) ||
        VL_FreeLockedMem(verite, locked))
        return 10;

    write_rect[1] = surface->front_buf_addr + 2 * (13 * SIZE + 2);
    fill_rect[1] = write_rect[1] + 2;
    dma_list(pio, write_rect, sizeof(write_rect) / sizeof(write_rect[0]));
    dma_list(request_a, fill_rect, sizeof(fill_rect) / sizeof(fill_rect[0]));
    if (V_IssueCommandsFIFO(verite, pio, pio + 1) ||
        V_IssueCommandsFIFO(verite, request_a, request_a + 1) ||
        VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, SIZE, SIZE, 2 * SIZE, &readback) ||
        pixels[13 * SIZE - 2] != 0xf800 || pixels[13 * SIZE - 1] != 0x07e0 ||
        pixels[13 * SIZE] != 0xffff || pixels[13 * SIZE + 1] != 0x001f ||
        pixels[13 * SIZE + 2] != 0xf800 || pixels[14 * SIZE + 2] != 0x07e0 ||
        pixels[13 * SIZE + 3] != 0xffe0 || pixels[14 * SIZE + 3] != 0xffe0)
        return 11;

    raw = VL_CreateCmdBuffer(verite, 8, 128);
    locked = VL_AllocLockedMem(verite, sizeof(*payload));
    if (!raw || !locked)
        return 12;
    fifo_words = VL_AddToCmdList(raw, sizeof(write) / sizeof(*write));
    if (!fifo_words)
        return 12;
    fifo_words[0] = 9;
    fifo_words[1] = surface->front_buf_addr + 2 * (14 * SIZE + 6);
    fifo_words[2] = 4;
    locked->v_addr[0] = 0xffe007ffUL;
    if (VL_AddDMACmd(raw, V_SHORT_FIFO_PORT, locked, locked->v_addr, 1))
        return 12;
    read[1] = write[1];
    read[4] = write_rect[1];
    fifo_words = VL_AddToCmdList(raw, sizeof(read) / sizeof(*read));
    if (!fifo_words)
        return 12;
    memcpy(fifo_words, read, sizeof(read));
    if (raw->dmaend_ptr != raw->dmastart_ptr + 3 || raw->dmaend_ptr->addr
        || raw->dmaend_ptr->length != 0x80000000ul)
        return 12;
    if (VL_IssueCmdBuffer(verite, raw) || VL_DestroyCmdBuffer(raw) || VL_FreeLockedMem(verite, locked) ||
        V_ReadData(verite, replies, sizeof(replies), V_SHORT_FIFO_PORT) != sizeof(replies) ||
        replies[0] != payload[0] || replies[1] != payload[1] ||
        V_ReadData(verite, replies, sizeof(replies), V_SHORT_FIFO_PORT) != sizeof(replies) ||
        (replies[0] & 0xffffu) != 0xf800 || (replies[1] & 0xffffu) != 0x07e0 ||
        VL_ReadSurface(verite, surface, V_SURFACE_FRONT_BUFFER, 0, 0, SIZE, SIZE, 2 * SIZE, &readback) ||
        pixels[14 * SIZE + 6] != 0x07ff || pixels[14 * SIZE + 7] != 0xffe0)
        return 12;

    show[1] = surface->front_buf_addr;
    dma_list(pio, show, sizeof(show) / sizeof(show[0]));
    if (V_Frame(verite, NULL, &timing) < 0 || active_mode() != 0x13 ||
        V_IssueCommandsFIFO(verite, pio, pio + 1) || read_vga_pixel() != 3)
        return 13;
    control.VideoEnableEn = 1;
    if (V_Frame(verite, &control, NULL) < 0 || !vga_blanked() || read_vga_pixel() != 3)
        return 13;
    control.VideoEnable = 1;
    if (V_Frame(verite, &control, NULL) < 0 || vga_blanked() || read_vga_pixel() != 3)
        return 13;
    result = probe_dma_snapshot(verite, surface);
    if (result)
        return result;
    if (VL_DestroySurface(verite, surface))
        return 14;
    result = probe_geometry(verite);
    return result ? result : probe_indexed_memory(verite);
}

int
main(void)
{
    v_verite board;
    const int original = active_mode();
    int result;

    if (V_OpenVerite(&board, NULL) != V_OPEN_OK)
        return 1;
    result = probe(&board);
    if (V_CloseVerite(&board) || active_mode() != original)
        result = 15;
    if (result) {
        printf("OpenSpeedy3D platform probe failed at %d\n", result);
        return result;
    }
    puts("OpenSpeedy3D platform, raw FIFO, DMA and VGA restore passed");
    return 0;
}
