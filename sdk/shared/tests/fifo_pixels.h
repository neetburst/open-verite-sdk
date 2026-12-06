/* SPDX-License-Identifier: MIT */
#ifndef OPENVERITE_FIFO_PIXELS_H
#define OPENVERITE_FIFO_PIXELS_H

#include <limits.h>

#if ULONG_MAX == 0xffffffffUL
typedef unsigned long fifo_word;
#elif UINT_MAX == 0xffffffffU
typedef unsigned int fifo_word;
#else
#error The FIFO fixture requires a 32-bit unsigned integer type.
#endif

#define FIFO_WIDTH 32
#define FIFO_HEIGHT 16
#define FIFO_PITCH (FIFO_WIDTH * 2)
#define FIFO_PIXELS (FIFO_WIDTH * FIFO_HEIGHT)
#define FIFO_PACKET_CAPACITY 96
#define FIFO_WORD_COUNT(words) (sizeof(words) / sizeof((words)[0]))
#define FIFO_FIXED(n) ((fifo_word) (n) * 65536u)
#define FIFO_XY(x, y) ((fifo_word) (x) << 16 | (y))
#define FIFO_STATE(op, shift, reg) ((fifo_word) (op) << 12 | (shift) << 7 | (reg))

enum fifo_fixture_stage {
    FIFO_MEMORY,
    FIFO_PARTICLES,
    FIFO_COMPOSITE,
    FIFO_QSPAN,
    FIFO_RECTANGLE,
    FIFO_SPRITE,
    FIFO_STAGE_COUNT
};

struct fifo_fixture_command {
    const char *name;
    const fifo_word *words;
    unsigned count;
};

/* Original payloads against the common September/April FIFO command layout. */
static const fifo_word memory_words[] = {
    13, 0, FIFO_PITCH, 8, 2, 0x18c318c3UL,
    9, 0, 4, 0x7bef39e7UL, 8
};

static const fifo_word particle_words[] = {
    37, 2, FIFO_XY(3, 3), FIFO_XY(5, 2), 0, 0xff00ff00UL,
           FIFO_XY(8, 5), FIFO_XY(3, 4), 0, 0xffff0000UL, 8
};

static const fifo_word composite_words[] = {
    12UL << 16 | 36, FIFO_XY(5, 4), FIFO_XY(3, 2), 0, 0, 65536, 65536,
    0xffff00ffUL, 0xffffff00UL, 0xff0000ffUL, 0xffffffffUL, 0xff00ffffUL, 0xffff0000UL, 8
};

static const fifo_word qspan_words[] = {
    FIFO_STATE(3, 0, 19), 0xff00ffffUL, 39, 0, 0, 0, 0,
    FIFO_XY(13, 2), 8, 0, 0, 0x800000UL, 0,
    FIFO_XY(14, 3), 6, 0, 0, 0x800000UL, 0,
    0x80000000UL, 8
};

static const fifo_word rectangle_words[] = {
    FIFO_STATE(3, 0, 19), 0xff0000ffUL, 1UL << 16 | 23, FIFO_FIXED(6), FIFO_FIXED(4),
    FIFO_FIXED(18), FIFO_FIXED(9), 8
};

static const fifo_word sprite_words[] = {
    14, 0, 4, FIFO_XY(4, 4), 0xffe007e0UL, FIFO_XY(4, 4), 0x001ff81fUL, 0, 8
};

static const struct fifo_fixture_command fifo_commands[] = {
    { "memory fill and write", memory_words, FIFO_WORD_COUNT(memory_words) },
    { "particles", particle_words, FIFO_WORD_COUNT(particle_words) },
    { "composite", composite_words, FIFO_WORD_COUNT(composite_words) },
    { "QSpan", qspan_words, FIFO_WORD_COUNT(qspan_words) },
    { "rectangle", rectangle_words, FIFO_WORD_COUNT(rectangle_words) },
    { "compressed sprite", sprite_words, FIFO_WORD_COUNT(sprite_words) }
};

static unsigned
fifo_fixture_setup(fifo_word *words, fifo_word base, fifo_word stride)
{
    static const fifo_word state[] = {
        2, FIFO_STATE(1, 0, 4), 0,
        FIFO_STATE(1, 0, 6), 4, FIFO_STATE(1, 8, 59), 0,
        FIFO_STATE(1, 0, 14), FIFO_WIDTH, FIFO_STATE(1, 0, 15), FIFO_HEIGHT,
        FIFO_STATE(10, 20, 71), 0, 8
    };
    unsigned i;

    for (i = 0; i < FIFO_WORD_COUNT(state); ++i)
        words[i] = state[i];
    words[2] = base;
    words[6] = stride;
    return FIFO_WORD_COUNT(state);
}

static unsigned
fifo_fixture_packet(fifo_word *words, unsigned step, fifo_word base)
{
    const struct fifo_fixture_command *command = &fifo_commands[step];
    unsigned i;

    for (i = 0; i < command->count; ++i)
        words[i] = command->words[i];
    if (step == FIFO_MEMORY) {
        words[1] = base + FIFO_PITCH + 4;
        words[7] = words[1] + 4;
    } else if (step == FIFO_SPRITE) {
        words[1] = base + 13 * FIFO_PITCH + 40;
    }
    return command->count;
}

static unsigned
fifo_fixture_burst(fifo_word *words, fifo_word base)
{
    unsigned step, cursor = 6;

    words[0] = 13;
    words[1] = base;
    words[2] = FIFO_PITCH;
    words[3] = FIFO_PITCH;
    words[4] = FIFO_HEIGHT;
    words[5] = 0;
    for (step = 0; step < FIFO_STAGE_COUNT; ++step)
        cursor += fifo_fixture_packet(words + cursor, step, base) - 1;
    words[cursor++] = 8;
    return cursor;
}

static unsigned short
fifo_fixture_pixel(unsigned step, unsigned x, unsigned y)
{
    static const unsigned short composite[] = { 0xf81f, 0xffe0, 0x001f, 0xffff, 0x07ff, 0xf800 };

    if (step >= FIFO_SPRITE && y == 13) {
        if (x == 22)
            return 0xffe0;
        if (x == 23)
            return 0x07e0;
        if (x == 26)
            return 0x001f;
        if (x == 27)
            return 0xf81f;
    }
    if (step >= FIFO_RECTANGLE && x >= 15 && x < 21 && y >= 7 && y < 11)
        return 0x001f;
    if (step >= FIFO_QSPAN && ((y == 2 && x >= 13 && x < 21) || (y == 3 && x >= 14 && x < 20)))
        return 0x07ff;
    if (step >= FIFO_COMPOSITE && x >= 5 && x < 8 && y >= 4 && y < 6)
        return composite[(y - 4) * 3 + x - 5];
    if (step >= FIFO_PARTICLES && x >= 8 && x < 11 && y >= 5 && y < 9)
        return 0xf800;
    if (step >= FIFO_PARTICLES && x >= 3 && x < 8 && y >= 3 && y < 5)
        return 0x07e0;
    if (x >= 2 && x < 6 && y >= 1 && y < 3) {
        if (y == 1 && x >= 4)
            return x == 4 ? 0x7bef : 0x39e7;
        return 0x18c3;
    }
    return 0;
}

#endif
