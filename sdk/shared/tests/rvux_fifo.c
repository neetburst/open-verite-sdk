/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board_host.h"
#include "fifo_pixels.h"

enum {
    FRAMEBUFFER = 0x100000,
    DESCRIPTOR_BASE = 0x10000,
    DESCRIPTOR_WORDS = 6,
    GUARD_BYTES = 8,
    GUARD_COLOR = 0x7d
};

static void
report_board_failure(rvux_board *board, const char *name, rdv_result status)
{
    uint32_t registers[5];

    rvux_board_diagnostic(board, registers);
    fprintf(stderr, "%s: result %d, PC %08x, FIFO %08x\n",
            name, (int) status, (unsigned) registers[0], (unsigned) registers[4]);
}

static bool
submit_packet(rvux_board *board, bool dma, const fifo_word *words, unsigned count, const char *name)
{
    uint32_t transfer[DESCRIPTOR_WORDS + FIFO_PACKET_CAPACITY];
    uint32_t *payload = transfer + DESCRIPTOR_WORDS;
    rdv_result status;
    unsigned split = count / 2;
    bool reply_seen = false;
    bool success = false;

    for (unsigned i = 0; i < count; ++i)
        payload[i] = (uint32_t) words[i];
    if (dma) {
        transfer[0] = DESCRIPTOR_BASE + DESCRIPTOR_WORDS * 4;
        transfer[1] = split * 4;
        transfer[2] = transfer[0] + transfer[1];
        transfer[3] = (count - split) * 4;
        transfer[4] = 0;
        transfer[5] = 0x80000000u;
        status = rvux_board_begin_dma(board, DESCRIPTOR_BASE, transfer, DESCRIPTOR_WORDS + count);
    } else {
        status = rvux_board_submit(board, payload, count);
    }

    if (status != RDV_OK) {
        report_board_failure(board, name, status);
        return false;
    }
    for (unsigned elapsed = 0; elapsed < 15000; elapsed += 25) {
        uint32_t reply;

        status = rvux_board_advance_us(board, 25);
        if (status != RDV_OK)
            break;
        while ((status = rvux_board_read_reply(board, &reply)) == RDV_OK) {
            if (reply == 8 || reply == UINT32_MAX)
                reply_seen = true;
        }
        if (status != RDV_STALL_OUTPUT)
            break;
        if (reply_seen && (!dma || rvux_board_dma_done(board))) {
            success = true;
            break;
        }
    }
    if (!success)
        report_board_failure(board, name, status);
    if (dma)
        rvux_board_end_dma(board);
    return success;
}

static bool
check_pixels(rvux_board *board, unsigned step)
{
    uint8_t bytes[GUARD_BYTES + FIFO_PITCH * FIFO_HEIGHT + GUARD_BYTES];
    unsigned mismatches = 0;
    rdv_result status = rvux_board_copy_vram(board, FRAMEBUFFER - GUARD_BYTES,
                                             bytes, sizeof(bytes), 2, false);

    if (status != RDV_OK) {
        report_board_failure(board, fifo_commands[step].name, status);
        return false;
    }
    for (unsigned i = 0; i < GUARD_BYTES; ++i) {
        if (bytes[i] != GUARD_COLOR || bytes[sizeof(bytes) - i - 1] != GUARD_COLOR) {
            fprintf(stderr, "%s: framebuffer guard was modified\n", fifo_commands[step].name);
            return false;
        }
    }
    for (unsigned y = 0; y < FIFO_HEIGHT; ++y) {
        for (unsigned x = 0; x < FIFO_WIDTH; ++x) {
            const uint8_t *pixel = bytes + GUARD_BYTES + y * FIFO_PITCH + x * 2;
            unsigned got = pixel[0] | (unsigned) pixel[1] << 8;
            unsigned expected = fifo_fixture_pixel(step, x, y);

            if (got != expected && ++mismatches <= 8)
                fprintf(stderr, "%s (%u,%u): %04x, expected %04x\n",
                        fifo_commands[step].name, x, y, got, expected);
        }
    }
    if (mismatches)
        fprintf(stderr, "%s: %u pixel mismatches\n", fifo_commands[step].name, mismatches);
    return !mismatches;
}

static bool
run_board(const uint8_t *image, size_t bytes, rdv_chip chip, bool dma)
{
    const rvux_board_options options = {
        .chip = chip, .vram_mib = 4, .core_khz = 50000, .memory_khz = 50000,
        .interpreter = true, .strict_io_alignment = true
    };
    uint8_t initial[GUARD_BYTES + FIFO_PITCH * FIFO_HEIGHT + GUARD_BYTES];
    fifo_word words[FIFO_PACKET_CAPACITY];
    rvux_board *board = rvux_board_create(&options);
    unsigned count;
    bool success = false;

    printf("RVUX V%x %s legacy firmware\n", (unsigned) chip, dma ? "descriptor DMA" : "PIO");
    if (!board)
        return false;
    memset(initial, GUARD_COLOR, sizeof(initial));
    memset(initial + GUARD_BYTES, 0, FIFO_PITCH * FIFO_HEIGHT);
    if (rvux_board_start_test_firmware(board, image, bytes) != RDV_OK
        || rvux_board_set_probe_mode(board, FRAMEBUFFER) != RDV_OK
        || rvux_board_copy_vram(board, FRAMEBUFFER - GUARD_BYTES, initial, sizeof(initial), 2, true) != RDV_OK
        || rvux_board_advance_us(board, 200) != RDV_OK)
        goto done;

    count = fifo_fixture_setup(words, FRAMEBUFFER, 0x30);
    if (!submit_packet(board, dma, words, count, "setup"))
        goto done;
    for (unsigned step = 0; step < FIFO_STAGE_COUNT; ++step) {
        count = fifo_fixture_packet(words, step, FRAMEBUFFER);
        if (!submit_packet(board, dma, words, count, fifo_commands[step].name) || !check_pixels(board, step))
            goto done;
        printf("  %s: %u pixels matched\n", fifo_commands[step].name, FIFO_PIXELS);
    }
    count = fifo_fixture_burst(words, FRAMEBUFFER);
    if (!submit_packet(board, dma, words, count, "mixed burst") || !check_pixels(board, FIFO_STAGE_COUNT - 1))
        goto done;
    printf("  mixed burst: %u words, %u pixels matched\n", count, FIFO_PIXELS);
    success = true;

done:
    rvux_board_destroy(board);
    return success;
}

int
main(int argc, char **argv)
{
    static uint8_t image[1024 * 1024 + 1];
    const rdv_chip models[] = { RDV_CHIP_V1000, RDV_CHIP_V2200 };
    FILE *program;
    size_t bytes;
    bool passed = true;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s <local UCUBE 1.1 SPD3D.UC>\n", argv[0]);
        return 2;
    }
    program = fopen(argv[1], "rb");
    if (!program) {
        perror(argv[1]);
        return 2;
    }
    bytes = fread(image, 1, sizeof(image), program);
    bool valid = !ferror(program) && bytes && bytes < sizeof(image);
    fclose(program);
    if (!valid)
        return 2;
    for (unsigned i = 0; i < FIFO_WORD_COUNT(models); ++i) {
        if (!run_board(image, bytes, models[i], false))
            passed = false;
        if (!run_board(image, bytes, models[i], true))
            passed = false;
    }
    return passed ? 0 : 1;
}
