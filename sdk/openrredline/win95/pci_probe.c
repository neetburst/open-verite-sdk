/* SPDX-License-Identifier: MIT */
#include "../src/verite/board_pci.h"

void WINAPI
ovpci_probe_entry(void)
{
    struct ovpci_device board;
    DWORD bytes = 0, error;
    char text[224];
    HANDLE driver = rr_pci_open("OVPCI.VXD");
    DWORD acquire_error = 0;
    int status = 1;
    HANDLE log;

    if (driver == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        wsprintfA(text, "OPEN OVPCI.VXD FAILED %lu\r\n", error);
    } else {
        if (rr_pci_query(driver, &board)) {
            if (!DeviceIoControl(driver, OVPCI_ACQUIRE, NULL, 0, NULL, 0, &bytes, NULL))
                acquire_error = GetLastError();
            wsprintfA(text, "PCI ID=%08lX BDF=%06lX COMMAND=%04lX\r\n"
                      "VRAM=%08lX IO=%08lX MMIO=%08lX MODE=%02lX ACQUIRE=%lu\r\n",
                      board.id, board.bdf, board.command, board.local_bar, board.io_bar,
                      board.mmio_bar, board.mode, acquire_error);
            status = 0;
        } else {
            error = GetLastError();
            wsprintfA(text, "PCI QUERY FAILED %lu\r\n", error);
        }
        CloseHandle(driver);
    }

    log = CreateFileA("OVPCI.LOG", GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS,
                      FILE_ATTRIBUTE_NORMAL, NULL);
    if (log != INVALID_HANDLE_VALUE) {
        WriteFile(log, text, (DWORD) lstrlenA(text), &bytes, NULL);
        CloseHandle(log);
    }
    ExitProcess(status);
}
