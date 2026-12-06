/* SPDX-License-Identifier: MIT */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board_host.h"
#include "../firmware/protocol.h"

enum {
    DMA_BASE = 0x10000,
    DMA_DESCRIPTOR_WORDS = 6,
    RGB565_BYTES = 2,
    GUARD_BYTES = 8,
    GUARD = 0x67,
    PIXELS = VUC_WIDTH * VUC_HEIGHT,
    MAX_IMAGE_BYTES = 1024 * 1024
};

struct operation {
    const char *name;
    uint32_t packet[VUC_PACKET_WORDS];
    uint32_t reply;
};

static const struct operation cases[] = {
    { "clear", { VUC_CLEAR, 90, 60, 17, 7, 0x2104 }, VUC_OK },
    { "positioned rectangle", { VUC_FILL_RECT, 5, 3, 21, 14, 0xf821 }, VUC_OK },
    { "overlap", { VUC_FILL_RECT, 8, 10, 11, 6, 0x05e0 }, VUC_OK },
    { "clip right and bottom", { VUC_FILL_RECT, 61, 43, 22, 16, 0x001d }, VUC_OK },
    { "maximum unsigned dimensions", { VUC_FILL_RECT, 58, 38, UINT32_MAX, UINT32_MAX, 0x6bb2 }, VUC_OK },
    { "exclude right boundary", { VUC_FILL_RECT, VUC_WIDTH, 0, 3, 7, 0xffff }, VUC_OK },
    { "exclude bottom boundary", { VUC_FILL_RECT, 0, VUC_HEIGHT, 3, 7, 0xffff }, VUC_OK },
    { "maximum unsigned position", { VUC_FILL_RECT, UINT32_MAX, UINT32_MAX, 3, 7, 0xffff }, VUC_OK },
    { "zero width", { VUC_FILL_RECT, 18, 19, 0, 9, 0xffff }, VUC_OK },
    { "zero height", { VUC_FILL_RECT, 18, 19, 12, 0, 0xffff }, VUC_OK },
    { "one pixel", { VUC_FILL_RECT, 63, 47, 1, 1, 0xfda0 }, VUC_OK },
    { "unknown opcode", { 0x7f, 0, 0, VUC_WIDTH, VUC_HEIGHT, 0xffff }, VUC_UNKNOWN }
};

static const struct operation halt = { "halt", { VUC_HALT, 0, 0, 0, 0, 0 }, VUC_OK };

enum { CASE_COUNT = sizeof(cases) / sizeof(cases[0]) };

struct framebuffer {
    uint8_t bytes[GUARD_BYTES + VUC_PITCH * VUC_HEIGHT + GUARD_BYTES];
};

static void
describe_failure(const rvux_board *board, const char *stage, rdv_result result)
{
    uint32_t detail[5];

    rvux_board_diagnostic(board, detail);
    fprintf(stderr, "%s: status=%d, PC=%08x, status at PC=%d, FIFO in/out=%u/%u\n",
            stage, (int)result, (unsigned)detail[0], (int)detail[1],
            (unsigned)(detail[4] & UINT16_MAX), (unsigned)(detail[4] >> 16));
}

static bool
expect_quiet(rvux_board *board, const char *stage)
{
    uint32_t word;
    rdv_result result = rvux_board_advance_us(board, 100);

    if (result == RDV_OK)
        result = rvux_board_read_reply(board, &word);
    if (result == RDV_STALL_OUTPUT)
        return true;
    describe_failure(board, stage, result);
    return false;
}

static bool
exchange(rvux_board *board, bool dma, const struct operation *operations, size_t count)
{
    uint32_t words[DMA_DESCRIPTOR_WORDS + CASE_COUNT * VUC_PACKET_WORDS] = {0};
    uint32_t *payload = words + DMA_DESCRIPTOR_WORDS;
    const unsigned payload_words = (unsigned)count * VUC_PACKET_WORDS;
    /* Put the descriptor boundary inside a packet in every transfer. */
    const unsigned split = payload_words / 2 + (count % 2 == 0 ? 1u : 0u);
    rdv_result result;
    unsigned elapsed = 0;
    const unsigned timeout = 10000;
    const unsigned step = 25;
    size_t replies = 0;
    bool complete = false;

    for (size_t i = 0; i < count; ++i)
        memcpy(payload + i * VUC_PACKET_WORDS, operations[i].packet, sizeof(operations[i].packet));

    if (dma) {
        words[0] = DMA_BASE + DMA_DESCRIPTOR_WORDS * sizeof(uint32_t);
        words[1] = split * sizeof(uint32_t);
        words[2] = words[0] + words[1];
        words[3] = (payload_words - split) * sizeof(uint32_t);
        words[4] = 0;
        words[5] = 0x80000000u;
        result = rvux_board_begin_dma(board, DMA_BASE, words, DMA_DESCRIPTOR_WORDS + payload_words);
    } else {
        result = rvux_board_submit(board, payload, payload_words);
    }
    if (result != RDV_OK) {
        describe_failure(board, "submit", result);
        return false;
    }

    while (elapsed < timeout) {
        uint32_t word;

        result = rvux_board_advance_us(board, step);
        if (result != RDV_OK)
            break;
        elapsed += step;

        while ((result = rvux_board_read_reply(board, &word)) == RDV_OK) {
            if (replies >= count) {
                fprintf(stderr, "unexpected extra firmware reply %#x\n", (unsigned)word);
                goto done;
            }
            if (word != operations[replies].reply) {
                fprintf(stderr, "%s: reply %#x, expected %#x\n", operations[replies].name,
                        (unsigned)word, (unsigned)operations[replies].reply);
                goto done;
            }
            ++replies;
        }
        if (result != RDV_STALL_OUTPUT)
            break;
        if (replies == count && (!dma || rvux_board_dma_done(board))) {
            complete = true;
            break;
        }
    }
    if (!complete)
        describe_failure(board, replies < count ? operations[replies].name : "DMA completion", result);

done:
    if (dma)
        rvux_board_end_dma(board);
    return complete;
}

static void
model_operation(uint16_t expected[PIXELS], const struct operation *operation)
{
    const uint32_t *packet = operation->packet;

    for (unsigned y = 0; y < VUC_HEIGHT; ++y) {
        for (unsigned x = 0; x < VUC_WIDTH; ++x) {
            if (packet[0] == VUC_CLEAR ||
                (packet[0] == VUC_FILL_RECT && x >= packet[1] && y >= packet[2] &&
                 x - packet[1] < packet[3] && y - packet[2] < packet[4]))
                expected[y * VUC_WIDTH + x] = (uint16_t)packet[5];
        }
    }
}

static bool
check_frame(rvux_board *board, struct framebuffer *frame,
            const uint16_t expected[PIXELS], const char *stage)
{
    rdv_result result = rvux_board_copy_vram(board, VUC_FRAMEBUFFER - GUARD_BYTES,
        frame->bytes, sizeof(frame->bytes), RGB565_BYTES, false);

    if (result != RDV_OK) {
        describe_failure(board, stage, result);
        return false;
    }
    for (size_t i = 0; i < GUARD_BYTES; ++i) {
        if (frame->bytes[i] != GUARD || frame->bytes[sizeof(frame->bytes) - i - 1] != GUARD) {
            fprintf(stderr, "%s: firmware wrote outside the framebuffer\n", stage);
            return false;
        }
    }
    for (unsigned y = 0; y < VUC_HEIGHT; ++y) {
        for (unsigned x = 0; x < VUC_WIDTH; ++x) {
            const uint8_t *pixel = frame->bytes + GUARD_BYTES + y * VUC_PITCH + x * RGB565_BYTES;
            const uint16_t got = (uint16_t)(pixel[0] | (unsigned)pixel[1] << 8);
            const uint16_t want = expected[y * VUC_WIDTH + x];
            if (got != want) {
                fprintf(stderr, "%s: RGB565 pixel (%u, %u) is %#06x, expected %#06x\n",
                        stage, x, y, (unsigned)got, (unsigned)want);
                return false;
            }
        }
    }
    return true;
}

static bool
run_case(const uint8_t *image, size_t bytes, rdv_chip chip, bool dma)
{
    const rvux_board_options options = {
        .chip = chip, .vram_mib = 4, .core_khz = 50000, .memory_khz = 50000,
        .interpreter = true, .strict_io_alignment = true
    };
    struct framebuffer frame;
    uint16_t expected[PIXELS];
    rvux_board *board = rvux_board_create(&options);
    bool passed = false;
    rdv_result result;

    printf("RVUX V%x %s firmware test\n", (unsigned)chip, dma ? "DMA" : "PIO");
    if (board == NULL) {
        fputs("Could not create the standalone RVUX board\n", stderr);
        return false;
    }

    result = rvux_board_start_test_firmware(board, image, bytes);
    if (result != RDV_OK) {
        describe_failure(board, "load firmware ELF", result);
        goto done;
    }
    memset(frame.bytes, GUARD, sizeof(frame.bytes));
    memset(expected, GUARD, sizeof(expected));
    result = rvux_board_copy_vram(board, VUC_FRAMEBUFFER - GUARD_BYTES,
        frame.bytes, sizeof(frame.bytes), RGB565_BYTES, true);
    if (result != RDV_OK) {
        describe_failure(board, "initialize RGB565 VRAM", result);
        goto done;
    }
    if (!expect_quiet(board, "boot idle") || !check_frame(board, &frame, expected, "boot idle"))
        goto done;

    for (size_t i = 0; i < CASE_COUNT; ++i) {
        model_operation(expected, &cases[i]);
        if (!exchange(board, dma, cases + i, 1) || !check_frame(board, &frame, expected, cases[i].name))
            goto done;
    }

    /* The burst exceeds a 32-word input FIFO and must retain packet order. */
    if (!exchange(board, dma, cases, CASE_COUNT) || !check_frame(board, &frame, expected, "burst"))
        goto done;
    if (!exchange(board, dma, &halt, 1) ||
        rvux_board_submit(board, cases[0].packet, VUC_PACKET_WORDS) != RDV_OK ||
        !expect_quiet(board, "post-halt command") || !check_frame(board, &frame, expected, "halt"))
        goto done;

    passed = true;
    printf("  %d RGB565 pixels matched after each command and a %d-word burst\n",
           PIXELS, CASE_COUNT * VUC_PACKET_WORDS);

done:
    rvux_board_destroy(board);
    return passed;
}

int
main(int argc, char **argv)
{
    static uint8_t image[MAX_IMAGE_BYTES + 1];
    const rdv_chip chips[] = { RDV_CHIP_V1000, RDV_CHIP_V2200 };
    FILE *program;
    size_t bytes;
    bool read_ok;
    bool passed = true;

    if (argc != 2) {
        fputs("Usage: rvux-firmware open-firmware.uc\n", stderr);
        return EXIT_FAILURE;
    }
    program = fopen(argv[1], "rb");
    if (program == NULL) {
        perror(argv[1]);
        return EXIT_FAILURE;
    }
    bytes = fread(image, 1, sizeof(image), program);
    read_ok = !ferror(program) && bytes > 0 && bytes <= MAX_IMAGE_BYTES;
    fclose(program);
    if (!read_ok) {
        fputs("Could not read the firmware ELF within the 1 MiB test limit\n", stderr);
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < sizeof(chips) / sizeof(chips[0]); ++i) {
        if (!run_case(image, bytes, chips[i], false))
            passed = false;
        if (!run_case(image, bytes, chips[i], true))
            passed = false;
    }
    return passed ? EXIT_SUCCESS : EXIT_FAILURE;
}
