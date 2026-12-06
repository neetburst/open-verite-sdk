/* SPDX-License-Identifier: MIT */
#include "board_pci.h"

enum { PCI_TIMEOUT_MS = 2000, FIFO_BATCH = 31 };

static void
copy_bytes(void *destination, const void *source, DWORD bytes)
{
    unsigned char *out = destination;
    const unsigned char *in = source;

    while (bytes--)
        *out++ = *in++;
}

HANDLE
rr_pci_open(const char *path)
{
    char name[MAX_PATH + 4] = "\\\\.\\";
    char full[MAX_PATH];
    DWORD length = GetFullPathNameA(path, sizeof(full), full, NULL);

    if (!length || length >= sizeof(full))
        return INVALID_HANDLE_VALUE;
    length = GetShortPathNameA(full, name + 4, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return INVALID_HANDLE_VALUE;
    return CreateFileA(name, 0, 0, NULL, 0, FILE_FLAG_DELETE_ON_CLOSE, NULL);
}

static int
control(HANDLE driver, DWORD command, const void *input, DWORD input_size, void *output, DWORD output_size)
{
    DWORD count = 0;

    return DeviceIoControl(driver, command, (void *) input, input_size, output, output_size, &count, NULL)
        && count == output_size;
}

int
rr_pci_query(HANDLE driver, struct ovpci_device *device)
{
    return control(driver, OVPCI_QUERY, NULL, 0, device, sizeof(*device))
        && (device->id == OVPCI_V1000 || device->id == OVPCI_V2X00);
}

int
rr_pci_read(HANDLE driver, DWORD address, void *data, DWORD size, DWORD pixel_bytes)
{
    const struct ovpci_memory request = { address, pixel_bytes };

    return control(driver, OVPCI_DOWNLOAD, &request, sizeof(request), data, size);
}

int
rr_pci_write(HANDLE driver, DWORD address, const void *data, DWORD size, DWORD pixel_bytes)
{
    struct ovpci_memory *request;
    int ok;

    if (size > OVPCI_VRAM_LIMIT)
        return 0;
    request = HeapAlloc(GetProcessHeap(), 0, sizeof(*request) + size);
    if (!request)
        return 0;
    request->address = address;
    request->pixel_bytes = pixel_bytes;
    if (size)
        copy_bytes(request + 1, data, size);
    ok = control(driver, OVPCI_UPLOAD, request, sizeof(*request) + size, NULL, 0);
    HeapFree(GetProcessHeap(), 0, request);
    return ok;
}

static DWORD
read_be(const unsigned char *data, unsigned bytes)
{
    DWORD word = 0;

    while (bytes--)
        word = (word << 8) | *data++;
    return word;
}

int
rr_pci_start(HANDLE driver, const unsigned char *image, DWORD size)
{
    const unsigned char *ph;
    DWORD entry, headers, address, offset, file_bytes, memory_bytes;
    unsigned char *segment;
    int ok;

    if (size < 52 || read_be(image, 4) != 0x7f454c46UL || read_be(image + 4, 3) != 0x010201
        || read_be(image + 16, 4) != 0x00023d32UL || read_be(image + 20, 4) != 1
        || read_be(image + 42, 4) != 0x00200001UL)
        return 0;
    entry = read_be(image + 24, 4);
    headers = read_be(image + 28, 4);
    if (headers < 52 || headers > size - 32)
        return 0;
    ph = image + headers;
    offset = read_be(ph + 4, 4);
    address = read_be(ph + 12, 4);
    file_bytes = read_be(ph + 16, 4);
    memory_bytes = read_be(ph + 20, 4);
    if (read_be(ph, 4) != 1 || read_be(ph + 8, 4) != address || !(read_be(ph + 24, 4) & 1)
        || address < OVPCI_FIRMWARE_BASE || address >= VUC_PCI_FRAMEBUFFER
        || memory_bytes > VUC_PCI_FRAMEBUFFER - address || file_bytes > memory_bytes
        || offset > size || file_bytes > size - offset
        || (entry & 3) || entry < address || entry - address >= file_bytes)
        return 0;
    segment = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, memory_bytes);
    if (!segment)
        return 0;
    copy_bytes(segment, image + offset, file_bytes);
    ok = control(driver, OVPCI_ACQUIRE, NULL, 0, NULL, 0)
        && rr_pci_write(driver, address, segment, memory_bytes, 1)
        && control(driver, OVPCI_START, &entry, sizeof(entry), NULL, 0)
        && rr_pci_sync(driver);
    HeapFree(GetProcessHeap(), 0, segment);
    return ok;
}

static int
wait_io(HANDLE driver, DWORD command, const void *input, DWORD input_size, void *output, DWORD output_size)
{
    DWORD begin = GetTickCount();

    do {
        if (control(driver, command, input, input_size, output, output_size))
            return 1;
        if (GetLastError() != ERROR_BUSY)
            return 0;
        Sleep(0);
    } while (GetTickCount() - begin < PCI_TIMEOUT_MS);
    return 0;
}

int
rr_pci_send(HANDLE driver, const DWORD *words, DWORD count)
{
    while (count) {
        DWORD batch = count < FIFO_BATCH ? count : FIFO_BATCH;

        if (!wait_io(driver, OVPCI_SEND, words, batch * sizeof(*words), NULL, 0))
            return 0;
        words += batch;
        count -= batch;
    }
    return 1;
}

int
rr_pci_sync(HANDLE driver)
{
    const DWORD sync = VUC_RASTER_SYNC;
    DWORD reply;

    return rr_pci_send(driver, &sync, 1) && wait_io(driver, OVPCI_RECEIVE, NULL, 0, &reply, sizeof(reply))
        && reply == sync;
}
