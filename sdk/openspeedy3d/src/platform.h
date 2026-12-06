/* SPDX-License-Identifier: MIT */
#ifndef OPENSPEEDY3D_PLATFORM_H
#define OPENSPEEDY3D_PLATFORM_H

#include <vlib/vlib.h>

v_open_status openspeedy_validate_open(const void *verite_param);
void openspeedy_platform_close(v_verite *verite);
int openspeedy_fifo_reply(v_verite *verite, v_u32 value);
v_u32 openspeedy_fifo_swap(v_u32 word, unsigned port);
int openspeedy_dump_fifo_descriptors(v_verite *verite, v_u32 address, FILE *file);
int openspeedy_decode_fifo(v_cmdbuffer *buffer, v_u32 *words, unsigned count);
void *openspeedy_resolve_host_memory(v_verite *verite, v_physaddr address, v_u32 byte_count);
v_surface *openspeedy_resolve_surface(v_verite *verite, v_u32 address, v_u32 *mask);
int openspeedy_resolve_memory_format(v_verite *verite, v_u32 address, v_u32 *format,
                                    v_u32 *linebytes, v_u32 *x);
int openspeedy_queue_fifo_memory_read(v_cmdbuffer *buffer, v_u32 address, v_u32 pitch,
                                    v_u32 row_bytes, v_u32 height, int linear);
int openspeedy_queue_fifo_indexed_write(v_cmdbuffer *buffer, v_u32 address, v_u32 pitch,
                                       v_u32 row_bytes, v_u32 rows, const v_u32 *words, int fill);
int openspeedy_queue_fifo_timer_read(v_cmdbuffer *buffer, unsigned timer);
int openspeedy_present(v_verite *verite, v_u32 width, v_u32 height, const v_u16 *pixels,
                      v_u32 format, const v_u32 *palette);
void openspeedy_restore_video(v_verite *verite);

#endif
