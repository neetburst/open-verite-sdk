/* SPDX-License-Identifier: MIT */
#include "pci.h"

enum {
    FIFO_DATA = 0, FIFO_FREE = 0x40, FIFO_READY = 0x41, MEM_ENDIAN = 0x43,
    DEBUG = 0x48, STATE_INDEX = 0x60, STATE_DATA = 0x64, MODE = 0x72,
    MODE_VGA = 2, MODE_DMA = 8,
    DEBUG_RESET = 1, DEBUG_HOLD = 2, DEBUG_STEP = 4, DEBUG_DIRECT_CLOCK = 8,
    STATE_INSTRUCTION = 128
};

struct dioc {
    unsigned long reserved[3], code;
    const void *input;
    unsigned long input_size;
    void *output;
    unsigned long output_size, *returned;
};

static struct ovpci_device device = { 0 };
static volatile unsigned char *vram = 0;
static unsigned long mapped_bar = 0;
static unsigned short port = 0;
static unsigned char saved_mode = 0, saved_endian = 0, clock_control = 0;
static int started = 0, opened = 0;

unsigned long __cdecl ovpci_config(unsigned long address);
void *__cdecl ovpci_map(unsigned long address, unsigned long bytes);

static unsigned char in_byte(unsigned short io);
#pragma aux in_byte = "in al,dx" parm [dx] value [al] modify exact [al];
static unsigned long in_word(unsigned short io);
#pragma aux in_word = "in eax,dx" parm [dx] value [eax] modify exact [eax];
static void out_byte(unsigned short io, unsigned char data);
#pragma aux out_byte = "out dx,al" parm [dx] [al] modify exact [];
static void out_word(unsigned short io, unsigned long data);
#pragma aux out_word = "out dx,eax" parm [dx] [eax] modify exact [];

static int
find_device(void)
{
    unsigned long config, id;

    for (config = 0x80000000UL; config < 0x81000000UL; config += 0x800) {
        id = ovpci_config(config);
        if (id == OVPCI_V1000 || id == OVPCI_V2X00) {
            device.id = id;
            device.bdf = config & 0x00ffff00UL;
            device.command = ovpci_config(config + 4) & 0xffff;
            device.local_bar = ovpci_config(config + 0x10);
            device.io_bar = ovpci_config(config + 0x14);
            device.mmio_bar = id == OVPCI_V2X00 ? ovpci_config(config + 0x18) : 0;
            device.mode = (device.command & 1) && (device.io_bar & 1)
                && device.io_bar >= 0x101 && device.io_bar <= 0xff01 && !(device.io_bar & 254)
                ? in_byte((unsigned short) ((device.io_bar & ~3UL) + MODE)) : 0xff;
            return 1;
        }
    }
    return 0;
}

static int
current_resources(void)
{
    unsigned long config = 0x80000000UL | device.bdf;

    return ovpci_config(config) == device.id && (ovpci_config(config + 4) & 3) == 3
        && ovpci_config(config + 0x10) == device.local_bar
        && ovpci_config(config + 0x14) == device.io_bar
        && (in_byte(port + MODE) & MODE_VGA);
}

static unsigned long
acquire(void)
{
    unsigned long base, io;

    if (port)
        return 0;
    if (!find_device())
        return 55;
    base = device.local_bar & ~15UL;
    io = device.io_bar & ~3UL;
    if ((device.command & 3) != 3 || (device.local_bar & 7) || !base
        || (base & 0xffffffUL) || !(device.io_bar & 1) || io < 0x100
        || io > 0xff00 || (io & 255))
        return 21;

    saved_mode = in_byte((unsigned short) (io + MODE));
    if (saved_mode == 0xff || !(saved_mode & MODE_VGA))
        return 170;

    /* This mapping is private to the VxD and cached for the fixed PCI BAR. */
    if (vram && mapped_bar != base)
        return 21;
    if (!vram) {
        void *mapping = ovpci_map(base, OVPCI_VRAM_LIMIT);

        if (!mapping || mapping == (void *) -1)
            return 8;
        vram = mapping;
        mapped_bar = base;
    }
    port = (unsigned short) io;
    saved_endian = in_byte(port + MEM_ENDIAN) & 3;
    clock_control = in_byte(port + DEBUG) & DEBUG_DIRECT_CLOCK;
    out_byte(port + MODE, saved_mode & ~MODE_DMA);
    return 0;
}

static void
release(void)
{
    if (port && current_resources()) {
        if (started) {
            out_byte(port + DEBUG, clock_control | DEBUG_RESET | DEBUG_HOLD);
            out_byte(port + DEBUG, clock_control | DEBUG_HOLD);
        }
        out_byte(port + MEM_ENDIAN, saved_endian);
        out_byte(port + MODE, saved_mode);
    }
    port = 0;
    started = 0;
}

static int
step_instruction(unsigned long instruction)
{
    unsigned retry;

    out_word(port + STATE_DATA, instruction);
    out_byte(port + DEBUG, clock_control | DEBUG_HOLD | DEBUG_STEP);
    for (retry = 0; retry < 2000; ++retry)
        if (!(in_byte(port + DEBUG) & DEBUG_STEP))
            return 1;
    return 0;
}

static unsigned long
start(unsigned long entry)
{
    unsigned char state_index;
    int ok;

    if (entry < OVPCI_FIRMWARE_BASE || entry >= OVPCI_VRAM_LIMIT || (entry & 3))
        return 87;
    started = 1;
    out_byte(port + DEBUG, clock_control | DEBUG_RESET | DEBUG_HOLD);
    out_byte(port + DEBUG, clock_control | DEBUG_HOLD);
    state_index = in_byte(port + STATE_INDEX);
    out_byte(port + STATE_INDEX, STATE_INSTRUCTION);
    /* Absolute JMP plus its delay slot. The next fetch is from PCI VRAM. */
    ok = step_instruction(0x6c000000UL | (entry >> 2)) && step_instruction(0);
    out_byte(port + STATE_INDEX, state_index);
    if (!ok)
        return 1460;
    out_byte(port + DEBUG, clock_control);
    return 0;
}

static unsigned long
copy_vram(volatile unsigned char *local, unsigned char *buffer, unsigned long bytes, int write)
{
    unsigned long offset = 0;

    if (!(((unsigned long) local | (unsigned long) buffer) & 3)) {
        while (bytes - offset >= 4) {
            volatile unsigned long *board_word = (volatile unsigned long *) (local + offset);
            unsigned long *host_word = (unsigned long *) (buffer + offset);

            if (write)
                *board_word = *host_word;
            else
                *host_word = *board_word;
            offset += 4;
        }
    }
    for (; offset < bytes; ++offset) {
        if (write)
            local[offset] = buffer[offset];
        else
            buffer[offset] = local[offset];
    }
    return bytes;
}

static unsigned long
memory(const struct dioc *request)
{
    const struct ovpci_memory *transfer = request->input;
    int write = request->code == OVPCI_UPLOAD;
    unsigned long bytes, address;
    unsigned char endian;
    volatile unsigned char *local;

    if (request->input_size < sizeof(*transfer) || !transfer)
        return 87;
    bytes = write ? request->input_size - sizeof(*transfer) : request->output_size;
    address = transfer->address;
    if (address < OVPCI_VRAM_FIRST || address > OVPCI_VRAM_LIMIT
        || bytes > OVPCI_VRAM_LIMIT - address
        || (address < OVPCI_FIRMWARE_BASE && bytes > OVPCI_FIRMWARE_BASE - address)
        || (address >= OVPCI_FIRMWARE_BASE && started)
        || (!write && (!request->output || !request->returned)))
        return 87;
    if (transfer->pixel_bytes == 1)
        endian = 1;
    else if (transfer->pixel_bytes == 2 && !((address | bytes) & 1))
        endian = 3;
    else
        return 87;

    local = vram + address;
    out_byte(port + MEM_ENDIAN, endian);
    if (write)
        copy_vram(local, (unsigned char *) (transfer + 1), bytes, 1);
    else
        *request->returned = copy_vram(local, request->output, bytes, 0);
    out_byte(port + MEM_ENDIAN, saved_endian);
    return 0;
}

static unsigned long
send(const struct dioc *request)
{
    const unsigned long *words = request->input;
    unsigned long count = request->input_size / sizeof(*words);
    unsigned long i;

    if (!words || !count || count > 31 || request->input_size % sizeof(*words))
        return 87;
    if ((in_byte(port + FIFO_FREE) & 31) < count)
        return 170;
    for (i = 0; i < count; ++i)
        out_word(port + FIFO_DATA, words[i]);
    return 0;
}

unsigned long __cdecl
ovpci_ioctl(const struct dioc *request)
{
    switch (request->code) {
        case 0:
            if (opened)
                return 170;
            opened = 1;
            return 0;
        case 0xffffffffUL:
            release();
            opened = 0;
            return 0;
        case OVPCI_QUERY:
            if (request->output_size != sizeof(device) || !request->output || !request->returned)
                return 87;
            if (!port && !find_device())
                return 55;
            *(struct ovpci_device *) request->output = device;
            *request->returned = sizeof(device);
            return 0;
        case OVPCI_ACQUIRE:
            return acquire();
    }
    if (!port || !current_resources())
        return 21;
    switch (request->code) {
        case OVPCI_UPLOAD:
        case OVPCI_DOWNLOAD:
            return memory(request);
        case OVPCI_START:
            if (started || !request->input || request->input_size != sizeof(unsigned long))
                return 87;
            return start(*(const unsigned long *) request->input);
        case OVPCI_SEND:
            return started ? send(request) : 21;
        case OVPCI_RECEIVE:
            if (!started || request->output_size != sizeof(unsigned long)
                || !request->output || !request->returned)
                return 87;
            if (!(in_byte(port + FIFO_READY) & 7))
                return 170;
            *(unsigned long *) request->output = in_word(port + FIFO_DATA);
            *request->returned = sizeof(unsigned long);
            return 0;
    }
    return 87;
}
