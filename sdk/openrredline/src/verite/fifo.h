/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_FIFO_H
#define OPENRREDLINE_FIFO_H

#include "../commands.h"

enum rr_fifo_packet {
    RR_FIFO_CONTEXT_INIT = 2,
    RR_FIFO_DISPLAY = 4,
    RR_FIFO_STEREO_DISPLAY = 5,
    RR_FIFO_WAIT_DISPLAY = 6,
    RR_FIFO_SYNC = 8,
    RR_FIFO_MEM_WRITE = 9,
    RR_FIFO_MEM_WRITE_RECT = 10,
    RR_FIFO_MEM_CLEAR_RECT = 13,
    RR_FIFO_MEM_WRITE_SPRITE = 14,
    RR_FIFO_DOT = 15,
    RR_FIFO_LINE = 16,
    RR_FIFO_POLYLINE = 17,
    RR_FIFO_INTLINE = 18,
    RR_FIFO_INTPOLYLINE = 19,
    RR_FIFO_AALINE = 20,
    RR_FIFO_SPAN = 21,
    RR_FIFO_SQUARE = 22,
    RR_FIFO_RECTANGLE = 23,
    RR_FIFO_TRIANGLE = 24,
    RR_FIFO_AAEDGE = 25,
    RR_FIFO_TRISTRIP = 26,
    RR_FIFO_TRIFAN = 27,
    RR_FIFO_AFFINE = 28,
    RR_FIFO_WARP = 29,
    RR_FIFO_BITBLT = 30,
    RR_FIFO_BITFILL = 31,
    RR_FIFO_PALETTE = 33,
    RR_FIFO_FRAME_MARKER = 35,
    RR_FIFO_COMPOSITE = 36,
    RR_FIFO_PARTICLES = 37,
    RR_FIFO_TRI_FILL = 38,
    RR_FIFO_QSPAN = 39,
    RR_FIFO_BITBLT_MEM = 41,
    RR_FIFO_LOOKUP = 42
};

struct rr_fifo_reader {
    const struct rr_command *commands;
    unsigned segment, end, offset;
};

struct rr_fifo_workspace {
    v_u32 *words;
    unsigned capacity;
};

struct rr_fifo_dispatch {
    v_handle handle;
    void *context;
    v_error (*submit)(void *context, const struct rr_command *command);
    struct rr_fifo_workspace *workspace;
    int validating;
};

int rr_fifo_word(struct rr_fifo_reader *reader, unsigned port, v_u32 *word);
int rr_fifo_known_command(v_u32 header);
v_error rr_fifo_packet(struct rr_fifo_reader *reader, const struct rr_fifo_dispatch *dispatch, v_u32 header);

#endif
