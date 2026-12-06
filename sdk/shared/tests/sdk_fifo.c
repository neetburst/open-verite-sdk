/* SPDX-License-Identifier: MIT */
#ifdef _WIN32
#include <openrredline/redline.h>
#else
#include <stdio.h>
#include <vlib/vlib.h>
#endif

#include "fifo_pixels.h"

#ifdef _WIN32
static void
log_message(const char *text)
{
    DWORD written;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), text, (DWORD) lstrlenA(text), &written, NULL);
}
#endif

static void
log_mismatch(const char *stage, unsigned x, unsigned y, unsigned got, unsigned expected)
{
#ifdef _WIN32
    char text[120];
    wsprintfA(text, "%s (%u,%u): %04x, expected %04x\r\n", stage, x, y, got, expected);
    log_message(text);
#else
    printf("%s (%u,%u): %04x, expected %04x\n", stage, x, y, got, expected);
#endif
}

static void
log_status(const char *stage, int status)
{
#ifdef _WIN32
    char text[80];
    wsprintfA(text, "%s: result %d\r\n", stage, status);
    log_message(text);
#else
    printf("%s: result %d\n", stage, status);
#endif
}

static int
check_pixels(const unsigned short *pixels, unsigned step)
{
    unsigned x, y;

    for (y = 0; y < FIFO_HEIGHT; ++y) {
        for (x = 0; x < FIFO_WIDTH; ++x) {
            unsigned got = pixels[y * FIFO_WIDTH + x];
            unsigned expected = fifo_fixture_pixel(step, x, y);

            if (got != expected) {
                log_mismatch(fifo_commands[step].name, x, y, got, expected);
                return 0;
            }
        }
    }
    return 1;
}

#ifdef _WIN32
static int
submit_packet(v_handle handle, v_cmdbuffer *commands, int dma, v_u32 *words, unsigned count)
{
    unsigned i, cut = count / 2;
    int status;
    v_u32 *stream;

    if (dma) {
        v_memory memory = V_AllocMemoryObject(handle, words, count * sizeof(*words));
        if (!memory)
            return V_ALLOC_FAILED;
        status = V_AddToDMAList(commands, V_WORD_FIFO_PORT, memory, words, cut);
        if (status == V_SUCCESS)
            status = V_AddToDMAList(commands, V_WORD_FIFO_PORT, memory, words + cut, count - cut);
        V_FreeMemoryObject(handle, memory);
        if (status != V_SUCCESS)
            return status;
        for (i = 0; i < count; ++i)
            words[i] = 0;
    } else {
        stream = V_AddToCmdList(commands, count);
        if (!stream)
            return V_CMDBUFFER_TOO_SMALL;
        for (i = 0; i < count; ++i)
            stream[i] = words[i];
    }
    return V_IssueCmdBuffer(handle, *commands);
}

static int
run_fixture(v_handle handle, int dma)
{
    v_buffer_group group;
    v_cmdbuffer commands;
    v_u32 address, stride, count, step;
    fifo_word words[FIFO_PACKET_CAPACITY];
    unsigned short pixels[FIFO_PIXELS];
    int stage;

    stage = V_CreateBufferGroup(handle, &group, NULL, 0, 1, V_PIXFMT_565, FIFO_WIDTH, FIFO_HEIGHT);
    if (stage != V_SUCCESS)
        return stage;
    commands = V_CreateCmdBuffer(handle, 8, sizeof(words));
    if (!commands)
        return V_ALLOC_FAILED;
    address = V_GetBufferAddress(group, 0);
    stride = V_GetBufferStride(group, 0);
    count = fifo_fixture_setup(words, address, stride);
    stage = submit_packet(handle, &commands, dma, words, (unsigned) count);
    if (stage != V_SUCCESS) {
        log_status("setup", stage);
        return 2;
    }
    for (step = 0; step < FIFO_STAGE_COUNT; ++step) {
        count = fifo_fixture_packet(words, (unsigned) step, address);
        stage = submit_packet(handle, &commands, dma, words, (unsigned) count);
        if (stage == V_SUCCESS)
            stage = V_ReadBuffer(handle, group, 0, 0, 0, FIFO_WIDTH, FIFO_HEIGHT, FIFO_PITCH, (v_u32 *) pixels);
        if (stage != V_SUCCESS) {
            log_status(fifo_commands[step].name, stage);
            return 3;
        }
        if (!check_pixels(pixels, (unsigned) step))
            return 4;
    }
    count = fifo_fixture_burst(words, address);
    stage = submit_packet(handle, &commands, dma, words, (unsigned) count);
    if (stage == V_SUCCESS)
        stage = V_ReadBuffer(handle, group, 0, 0, 0, FIFO_WIDTH, FIFO_HEIGHT, FIFO_PITCH, (v_u32 *) pixels);
    if (stage != V_SUCCESS) {
        log_status("mixed burst", stage);
        return 6;
    }
    if (!check_pixels(pixels, FIFO_STAGE_COUNT - 1))
        return 6;
    if (V_DestroyCmdBuffer(commands) != V_SUCCESS || V_DestroyBufferGroup(handle, group) != V_SUCCESS)
        return 5;
    log_message(dma ? "OpenRRedline descriptor submission RGB565 passed.\r\n"
                    : "OpenRRedline command list RGB565 passed.\r\n");
    return 0;
}

void WINAPI
openrredline_fifo_entry(void)
{
    v_handle handle;
    int status = V_CreateVerite(0, NULL, &handle, NULL);

    if (status == V_SUCCESS) {
        status = run_fixture(handle, 0);
        if (!status)
            status = run_fixture(handle, 1);
        if (V_DestroyVerite(handle) != V_SUCCESS && !status)
            status = 6;
    }
    ExitProcess((UINT) status);
}
#else
static int
submit_packet(v_verite *handle, v_memory *locked, v_u32 *words, unsigned count)
{
    v_dmalist_entry local[3];
    v_dmalist_entry *chain = local;
    unsigned cut = count / 2;
    unsigned i;
    int status;
    v_u32 reply;

    if (locked) {
        v_physaddr base = locked->p_addr[0];
        v_u32 *payload = locked->v_addr + sizeof(local) / sizeof(*payload);

        chain = (v_dmalist_entry *) locked->v_addr;
        for (i = 0; i < count; ++i)
            payload[i] = words[i];
        chain[0].addr = (v_u32 *) (base + sizeof(local));
        chain[1].addr = (v_u32 *) (base + sizeof(local) + cut * sizeof(*words));
    } else {
        chain[0].addr = words;
        chain[1].addr = words + cut;
    }
    chain[0].length = cut * sizeof(*words);
    chain[1].length = (count - cut) * sizeof(*words);
    chain[2].length = 0x80000000UL;
    chain[2].addr = NULL;
    if (locked) {
        v_physaddr base = locked->p_addr[0];
        status = V_IssueCommandsDMA(handle, chain, base, chain + 2, base + 2 * sizeof(*chain));
    } else {
        status = V_IssueCommandsFIFO(handle, chain, chain + 2);
    }
    if (status != V_SUCCESS)
        return status;
    if (V_ReadData(handle, &reply, sizeof(reply), V_WORD_FIFO_PORT) != sizeof(reply) || reply != 0xffffffffUL)
        return -1;
    return V_SUCCESS;
}

static int
run_fixture(v_verite *handle, int dma)
{
    v_memory *locked = NULL;
    v_surface *surface;
    fifo_word words[FIFO_PACKET_CAPACITY];
    unsigned short pixels[FIFO_PIXELS];
    v_u32 *frame = (v_u32 *) pixels;
    v_u32 address, stride;
    unsigned count, step;
    int status;

    surface = VL_CreateSurface(handle, V_SURFACE_FRONT_BUFFER, V_PIXFMT_565, FIFO_WIDTH, FIFO_HEIGHT);
    if (!surface)
        return 1;
    if (dma) {
        locked = VL_AllocLockedMem(handle, 3 * sizeof(v_dmalist_entry) + sizeof(words));
        if (!locked || v_GetPhysicalPages(handle, locked) != V_SUCCESS)
            return 1;
    }
    address = surface->front_buf_addr;
    stride = V_Stride(handle, FIFO_PITCH);
    count = fifo_fixture_setup(words, address, stride);
    status = submit_packet(handle, locked, words, count);
    if (status != V_SUCCESS) {
        log_status("setup", status);
        return 2;
    }
    for (step = 0; step < FIFO_STAGE_COUNT; ++step) {
        count = fifo_fixture_packet(words, step, address);
        status = submit_packet(handle, locked, words, count);
        if (status == V_SUCCESS)
            status = VL_ReadSurface(handle, surface, V_SURFACE_FRONT_BUFFER,
                                    0, 0, FIFO_WIDTH, FIFO_HEIGHT, FIFO_PITCH, &frame);
        if (status != V_SUCCESS) {
            log_status(fifo_commands[step].name, status);
            return 3;
        }
        if (!check_pixels(pixels, step))
            return 4;
    }
    count = fifo_fixture_burst(words, address);
    status = submit_packet(handle, locked, words, count);
    if (status == V_SUCCESS)
        status = VL_ReadSurface(handle, surface, V_SURFACE_FRONT_BUFFER,
                                0, 0, FIFO_WIDTH, FIFO_HEIGHT, FIFO_PITCH, &frame);
    if (status != V_SUCCESS) {
        log_status("mixed burst", status);
        return 6;
    }
    if (!check_pixels(pixels, FIFO_STAGE_COUNT - 1))
        return 6;
    if (VL_DestroySurface(handle, surface) != V_SUCCESS || (locked && VL_FreeLockedMem(handle, locked) != V_SUCCESS))
        return 5;
    puts(dma ? "OpenSpeedy3D descriptor DMA RGB565 passed." : "OpenSpeedy3D raw FIFO RGB565 passed.");
    return 0;
}

int
main(void)
{
    v_verite board;
    int status;

    if (V_OpenVerite(&board, NULL) != V_OPEN_OK)
        return 1;
    status = run_fixture(&board, 0);
    if (!status)
        status = run_fixture(&board, 1);
    if (V_CloseVerite(&board) != V_SUCCESS && !status)
        status = 6;
    return status;
}
#endif
