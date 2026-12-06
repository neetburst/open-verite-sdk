/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rdv2x/device.h"

enum {
    VERITE_MACHINE = 0x3d32,
    ELF_HEADER_SIZE = 52,
    PROGRAM_HEADER_SIZE = 32,
    PT_LOAD = 1,
    PF_X = 1,
    MAILBOX = 0x100,
    RELOCATED_ADDRESS = 0x2000,
    WRITE_MAILBOX_OFFSET = 20
};

static uint8_t image[1024 * 1024];
static uint8_t vram[1024 * 1024];

static uint16_t
be16(const uint8_t *bytes)
{
    return (uint16_t) ((unsigned) bytes[0] << 8 | bytes[1]);
}

static uint32_t
be32(const uint8_t *bytes)
{
    return (uint32_t) be16(bytes) << 16 | be16(bytes + 2);
}

static bool
load_image(size_t size, uint32_t *entry)
{
    static const uint8_t elf_id[] = { 0x7f, 'E', 'L', 'F', 1, 2, 1 };
    uint32_t offset;
    unsigned count, i;
    bool entry_is_loaded = false;

    if (size < ELF_HEADER_SIZE || memcmp(image, elf_id, sizeof(elf_id)) != 0
        || be16(image + 16) != 2 || be16(image + 18) != VERITE_MACHINE
        || be16(image + 42) != PROGRAM_HEADER_SIZE)
        return false;

    *entry = be32(image + 24);
    offset = be32(image + 28);
    count = be16(image + 44);
    if ((*entry & 3) || offset > size || count > (size - offset) / PROGRAM_HEADER_SIZE)
        return false;

    memset(vram, 0, sizeof(vram));
    for (i = 0; i < count; ++i) {
        const uint8_t *header = image + offset + i * PROGRAM_HEADER_SIZE;
        uint32_t source, address, file_bytes, memory_bytes;

        if (be32(header) != PT_LOAD)
            continue;
        source = be32(header + 4);
        address = be32(header + 12);
        file_bytes = be32(header + 16);
        memory_bytes = be32(header + 20);
        if (source > size || file_bytes > size - source || file_bytes > memory_bytes
            || address > sizeof(vram) || memory_bytes > sizeof(vram) - address)
            return false;
        memcpy(vram + address, image + source, file_bytes);
        memset(vram + address + file_bytes, 0, memory_bytes - file_bytes);
        if ((be32(header + 24) & PF_X) && *entry >= address && file_bytes >= 4
            && *entry - address <= file_bytes - 4)
            entry_is_loaded = true;
    }
    return entry_is_loaded;
}

static bool
run_on_chip(size_t size, rdv_chip chip)
{
    rdv_device device;
    uint32_t entry, result;

    if (!load_image(size, &entry)) {
        fputs("Invalid or unsupported Vérité ELF32 executable\n", stderr);
        return false;
    }

    rdv_device_init(&device, chip, vram, sizeof(vram), NULL, 0);
    rdv_risc_host_start(&device.risc, entry);
    rdv_risc_run(&device.risc, 1000);
    if (!device.risc.halted || device.risc.faulted) {
        fprintf(stderr, "V%x: execution failed at 0x%08x (%d)\n", (unsigned) chip,
                (unsigned) device.risc.fault_pc, device.risc.last_error);
        return false;
    }
    if (rdv_memory_read(&device.mem, MAILBOX, 4, &result) != RDV_OK || result != 42) {
        fprintf(stderr, "V%x: incorrect arithmetic or memory result\n", (unsigned) chip);
        return false;
    }
    if (rdv_memory_read(&device.mem, RELOCATED_ADDRESS, 4, &result) != RDV_OK
        || result != entry + WRITE_MAILBOX_OFFSET) {
        fprintf(stderr, "V%x: incorrect absolute relocation in .data\n", (unsigned) chip);
        return false;
    }

    printf("RVUX V%x executed Vérité ELF32 from 0x%04x, wrote 42, and verified the data relocation\n",
           (unsigned) chip, (unsigned) entry);
    return true;
}

int
main(int argc, char **argv)
{
    FILE *file;
    size_t bytes;
    bool complete;

    if (argc != 2) {
        fputs("Usage: rvux-smoke <smoke.uc>\n", stderr);
        return 2;
    }
    file = fopen(argv[1], "rb");
    if (!file) {
        perror(argv[1]);
        return 2;
    }
    bytes = fread(image, 1, sizeof(image), file);
    complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete) {
        fputs("Microcode exceeds the probe's file size limit or could not be read\n", stderr);
        return 2;
    }
    return !run_on_chip(bytes, RDV_CHIP_V1000) || !run_on_chip(bytes, RDV_CHIP_V2200);
}
