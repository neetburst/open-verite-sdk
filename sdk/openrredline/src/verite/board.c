/* SPDX-License-Identifier: MIT */
#include "board.h"
#include "board_pci.h"
#include "../../../risc-toolchain/firmware/protocol.h"

/* Fixed little-endian wire fields used by the standalone RVUX worker. */
enum { WORKER_OPEN = 1, WORKER_FIFO, WORKER_SYNC, WORKER_READ, WORKER_WRITE,
       WORKER_CLOSE = 7, FIFO_WORDS = 2048 };

struct worker_message {
    DWORD magic, opcode, status, bytes, arg[6];
};

struct rr_board {
    HANDLE input, output, process, pci;
    unsigned used;
    int dirty, failed;
    v_u32 fifo[FIFO_WORDS];
};

static int
transfer(HANDLE pipe, void *data, DWORD size, int write)
{
    unsigned char *cursor = data;
    DWORD start = GetTickCount();

    while (size) {
        DWORD count;

        if (write) {
            if (!WriteFile(pipe, cursor, size, &count, NULL) || !count)
                return 0;
        } else {
            DWORD ready;

            if (!PeekNamedPipe(pipe, NULL, 0, NULL, &ready, NULL)
                || GetTickCount() - start > 10000)
                return 0;
            if (!ready) {
                Sleep(1);
                continue;
            }
            if (!ReadFile(pipe, cursor, ready < size ? ready : size, &count, NULL) || !count)
                return 0;
        }
        cursor += count;
        size -= count;
    }
    return 1;
}

static int
request(struct rr_board *board, struct worker_message *message,
        const void *input, void *output, DWORD output_bytes)
{
    struct worker_message reply;

    if (board->failed)
        return 0;
    message->magic = 0x314e5652UL;
    if (!transfer(board->input, message, sizeof(*message), 1)
        || !transfer(board->input, (void *) input, message->bytes, 1)
        || !transfer(board->output, &reply, sizeof(reply), 0)
        || reply.magic != message->magic || reply.opcode != message->opcode
        || reply.status || reply.bytes != output_bytes
        || (message->opcode == WORKER_SYNC && reply.arg[0] != VUC_RASTER_SYNC)
        || !transfer(board->output, output, output_bytes, 0)) {
        board->failed = 1;
        return 0;
    }
    return 1;
}

static int
spawn_worker(struct rr_board *board, const char *path)
{
    SECURITY_ATTRIBUTES inherit = { sizeof(inherit), NULL, TRUE };
    STARTUPINFOA startup = { 0 };
    PROCESS_INFORMATION process;
    HANDLE child_in = NULL, child_out = NULL, in = NULL, out = NULL, self = GetCurrentProcess();
    int ok = 0;

    if (!CreatePipe(&child_in, &in, &inherit, 0) || !CreatePipe(&out, &child_out, &inherit, 0)
        || !DuplicateHandle(self, in, self, &board->input, 0, FALSE, DUPLICATE_SAME_ACCESS)
        || !DuplicateHandle(self, out, self, &board->output, 0, FALSE, DUPLICATE_SAME_ACCESS))
        goto cleanup;
    CloseHandle(in);
    CloseHandle(out);
    in = out = NULL;
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    startup.hStdInput = child_in;
    startup.hStdOutput = child_out;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    if (!CreateProcessA(path, NULL, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process))
        goto cleanup;
    board->process = process.hProcess;
    CloseHandle(process.hThread);
    ok = 1;

cleanup:
    if (in) CloseHandle(in);
    if (out) CloseHandle(out);
    if (child_in) CloseHandle(child_in);
    if (child_out) CloseHandle(child_out);
    return ok;
}

static int
load_firmware(struct rr_board *board, const char *path)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD size, got;
    void *image;
    int ok = 0;

    if (file == INVALID_HANDLE_VALUE)
        return 0;
    size = GetFileSize(file, NULL);
    image = size && size <= 0x40000 ? HeapAlloc(GetProcessHeap(), 0, size) : NULL;
    if (image && ReadFile(file, image, size, &got, NULL) && got == size) {
        struct worker_message open = { 0, WORKER_OPEN, 0, size, { 0x2200, 4, 75000, 100000, 1, 0 } };
        struct worker_message sync = { 0, WORKER_SYNC, 0, 0, { VUC_RASTER_SYNC } };

        if (board->pci)
            ok = rr_pci_start(board->pci, image, size);
        else
            ok = request(board, &open, image, NULL, 0) && request(board, &sync, NULL, NULL, 0);
    }
    if (image)
        HeapFree(GetProcessHeap(), 0, image);
    CloseHandle(file);
    return ok;
}

v_error
rr_board_open(struct rr_board **out)
{
    struct rr_board *board;
    char worker[MAX_PATH], firmware[MAX_PATH], pci[MAX_PATH];
    DWORD worker_len = GetEnvironmentVariableA("OPENVERITE_RVUX_WORKER", worker, sizeof(worker));
    DWORD firmware_len = GetEnvironmentVariableA("OPENVERITE_FIRMWARE", firmware, sizeof(firmware));
    DWORD pci_len = GetEnvironmentVariableA("OPENVERITE_PCI_DRIVER", pci, sizeof(pci));
    int ok;

    *out = NULL;
    if (!worker_len && !firmware_len && !pci_len)
        return V_SUCCESS;
    if ((worker_len && pci_len) || (!worker_len && !pci_len) || !firmware_len || worker_len >= sizeof(worker)
        || firmware_len >= sizeof(firmware) || pci_len >= sizeof(pci))
        return V_CANNOT_LOAD_UCODE;
    board = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*board));
    if (!board)
        return V_ALLOC_FAILED;
    if (pci_len) {
        HANDLE driver = rr_pci_open(pci);
        struct ovpci_device device;

        if (driver != INVALID_HANDLE_VALUE)
            board->pci = driver;
        ok = board->pci && rr_pci_query(board->pci, &device);
    } else {
        ok = spawn_worker(board, worker);
    }
    if (!ok || !load_firmware(board, firmware)) {
        rr_board_close(board);
        return V_CANNOT_LOAD_UCODE;
    }
    *out = board;
    return V_SUCCESS;
}

int
rr_board_enum(v_verite_info *info)
{
    char path[MAX_PATH];
    DWORD length = GetEnvironmentVariableA("OPENVERITE_PCI_DRIVER", path, sizeof(path));
    struct ovpci_device device;
    HANDLE driver;
    int ok;

    if (!length)
        return 1;
    if (length >= sizeof(path))
        return 0;
    driver = rr_pci_open(path);
    if (driver == INVALID_HANDLE_VALUE)
        return 0;
    ok = rr_pci_query(driver, &device);
    if (ok) {
        info->veriteID = device.id >> 16;
        info->memBase = device.local_bar & ~15UL;
        info->memMappedIoBase = device.id == OVPCI_V2X00 ? device.mmio_bar & ~15UL : 0;
        info->memSize = OVPCI_VRAM_LIMIT;
        info->ioBase = (v_u16) (device.io_bar & ~3UL);
        info->busMaster = (device.command & 4) != 0;
        info->vgaDevice = (device.mode & 2) != 0;
    }
    CloseHandle(driver);
    return ok;
}

v_u32
rr_board_vram_end(const struct rr_board *board)
{
    return board && board->pci ? OVPCI_FIRMWARE_BASE : 0x400000UL;
}

void
rr_board_close(struct rr_board *board)
{
    if (!board)
        return;
    if (board->pci)
        CloseHandle(board->pci);
    if (board->input)
        CloseHandle(board->input);
    if (board->output)
        CloseHandle(board->output);
    if (board->process) {
        if (WaitForSingleObject(board->process, 2000) == WAIT_TIMEOUT)
            TerminateProcess(board->process, 1);
        CloseHandle(board->process);
    }
    HeapFree(GetProcessHeap(), 0, board);
}

static int
send_fifo(struct rr_board *board)
{
    struct worker_message fifo = { 0, WORKER_FIFO, 0, board->used * sizeof(v_u32), { 0 } };

    if (board->used) {
        int ok = board->pci ? rr_pci_send(board->pci, board->fifo, board->used)
                            : request(board, &fifo, board->fifo, NULL, 0);
        if (!ok) {
            board->failed = 1;
            return 0;
        }
    }
    board->used = 0;
    return !board->failed;
}

int
rr_board_emit(struct rr_board *board, const v_u32 *words, unsigned count)
{
    unsigned i;

    if (board->failed || count > FIFO_WORDS || (count > FIFO_WORDS - board->used && !send_fifo(board)))
        return 0;
    for (i = 0; i < count; ++i)
        board->fifo[board->used++] = words[i];
    board->dirty = 1;
    return 1;
}

int
rr_board_flush(struct rr_board *board)
{
    struct worker_message sync = { 0, WORKER_SYNC, 0, 0, { VUC_RASTER_SYNC } };

    if (board->failed)
        return 0;
    if (!board->dirty)
        return 1;
    if (!send_fifo(board) || !(board->pci ? rr_pci_sync(board->pci) : request(board, &sync, NULL, NULL, 0))) {
        board->failed = 1;
        return 0;
    }
    board->dirty = 0;
    return 1;
}

int
rr_board_write(struct rr_board *board, v_foreignAddress address, const void *data, unsigned bytes)
{
    struct worker_message write = { 0, WORKER_WRITE, 0, bytes, { address, bytes, 2 } };

    return rr_board_flush(board)
        && (board->pci ? rr_pci_write(board->pci, address, data, bytes, 2)
                       : request(board, &write, data, NULL, 0));
}

int
rr_board_read(struct rr_board *board, v_foreignAddress address, void *data, unsigned bytes)
{
    struct worker_message read = { 0, WORKER_READ, 0, 0, { address, bytes, 2 } };

    return rr_board_flush(board)
        && (board->pci ? rr_pci_read(board->pci, address, data, bytes, 2)
                       : request(board, &read, NULL, data, bytes));
}

int
rr_board_fill(struct rr_board *board, v_foreignAddress address, unsigned pitch,
              unsigned width, unsigned height, unsigned value)
{
    v_u32 words[] = { VUC_RASTER_FILL, address, pitch, width, height, value };

    return rr_board_emit(board, words, sizeof(words) / sizeof(words[0]));
}

int
rr_board_lookup(struct rr_board *board, v_foreignAddress table, v_foreignAddress address,
                const unsigned char *indices, unsigned count)
{
    v_u32 header[] = { VUC_RASTER_LOOKUP, table, address, count };
    unsigned column;

    if (!rr_board_emit(board, header, sizeof(header) / sizeof(header[0])))
        return 0;
    for (column = 0; column < count;) {
        v_u32 packed = 0;
        unsigned lane;

        for (lane = 0; lane < 4 && column < count; ++lane)
            packed |= (v_u32) indices[column++] << (lane * 8);
        if (!rr_board_emit(board, &packed, 1))
            return 0;
    }
    return 1;
}
