/* SPDX-License-Identifier: MIT */
#ifndef OPENRREDLINE_BOARD_H
#define OPENRREDLINE_BOARD_H

#include "../commands.h"

struct rr_board;

struct rr_board_surface {
    v_foreignAddress address;
    unsigned width, height, pitch, format;
};

v_error rr_board_open(struct rr_board **board);
int rr_board_enum(v_verite_info *info);
v_u32 rr_board_vram_end(const struct rr_board *board);
void rr_board_close(struct rr_board *board);
int rr_board_write(struct rr_board *board, v_foreignAddress address, const void *data, unsigned bytes);
int rr_board_read(struct rr_board *board, v_foreignAddress address, void *data, unsigned bytes);
int rr_board_flush(struct rr_board *board);
int rr_board_emit(struct rr_board *board, const v_u32 *words, unsigned count);
int rr_board_fill(struct rr_board *board, v_foreignAddress address, unsigned pitch,
                  unsigned width, unsigned height, unsigned value);
int rr_board_lookup(struct rr_board *board, v_foreignAddress table, v_foreignAddress address,
                    const unsigned char *indices, unsigned count);
int rr_board_triangle(struct rr_board *board, const struct rr_board_surface *target,
                      const struct rr_board_surface *texture, unsigned texture_func, unsigned clamp,
                      const struct rr_board_surface *depth, const ov_color_state *color,
                      unsigned depth_mode, unsigned depth_write, unsigned depth_value,
                      const ov_triangle *triangle);
int rr_board_qspans(struct rr_board *board, const struct rr_board_surface *target,
                    const struct rr_board_surface *texture, unsigned texture_func, unsigned clamp,
                    const struct rr_board_surface *depth, const ov_color_state *color,
                    unsigned depth_mode, unsigned depth_write, const v_u32 *data, unsigned count);
int rr_board_pitch(unsigned pitch);

#endif
