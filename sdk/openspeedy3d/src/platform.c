/* SPDX-License-Identifier: MIT */
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"

#define FIFO_LINK_BIT 0x80000000UL

enum {
    PLATFORM_SLOT = 0,
    FIFO_WORD_LIMIT = 65536,
    FIFO_INPUT_WORDS = 32,
    FIFO_OUTPUT_WORDS = 8
};

struct fifo_submission {
    v_cmdbuffer *buffer;
    v_dmalist_entry *token;
    struct fifo_submission *next;
};

struct platform_state {
    v_u32 *replies;
    unsigned reply_first, reply_count, reply_capacity;
    struct fifo_submission *first, *last;
    unsigned endian;
};

static struct platform_state *
get_platform(v_verite *verite, int allocate)
{
    struct platform_state *platform;

    if (!verite || !verite->software)
        return NULL;
    platform = (struct platform_state *)verite->library_reserved[PLATFORM_SLOT];
    if (!platform && allocate) {
        platform = calloc(1, sizeof(*platform));
        verite->library_reserved[PLATFORM_SLOT] = (v_u32)platform;
    }
    return platform;
}

v_open_status
openspeedy_validate_open(const void *verite_param)
{
    const v_verite_param *parameters = verite_param;

    if (!parameters)
        return V_OPEN_OK;
    if (parameters->microcode)
        return V_OPEN_FAIL_LOADSPD3D;
    if ((parameters->major_version || parameters->minor_version) &&
        (parameters->major_version != V_RELEASE_MAJOR || parameters->minor_version > V_RELEASE_MINOR))
        return V_OPEN_FAIL_VERSION;
    return V_OPEN_OK;
}

void
openspeedy_platform_close(v_verite *verite)
{
    struct platform_state *state = get_platform(verite, 0);

    openspeedy_restore_video(verite);
    if (state) {
        while (state->first) {
            struct fifo_submission *job = state->first;
            state->first = job->next;
            free(job);
        }
        free(state->replies);
        free(state);
        verite->library_reserved[PLATFORM_SLOT] = 0;
    }
}

v_u32
V_Linebytes(v_verite *verite, v_u32 stride)
{
    static const v_u16 coarse[8] = {0, 256, 512, 1024, 4, 768, 576, 1152};
    static const v_u16 fine[8] = {0, 16, 32, 64, 128, 1024, 2048, 4096};
    (void)verite;

    return coarse[stride & 7] + fine[(stride >> 4) & 7];
}

v_u32
V_Stride(v_verite *verite, v_u32 linebytes)
{
    v_u32 code, best = 0, bytes = ULONG_MAX;

    for (code = 0; code < 0x80; ++code) {
        v_u32 candidate;
        if (code & 8)
            continue;
        candidate = V_Linebytes(verite, code);
        if (candidate == linebytes)
            return code;
        if (candidate > linebytes && candidate < bytes) {
            best = code;
            bytes = candidate;
        }
    }
    return best;
}

int
V_MemEndianSet(v_verite *verite, v_u8 mem_endian)
{
    struct platform_state *state;

    if (!verite || !verite->software || mem_endian > 3)
        return V_PARAM_ERROR;
    state = get_platform(verite, 1);
    if (!state)
        return V_ALLOC_ERROR;
    state->endian = mem_endian;
    return V_SUCCESS;
}

int
V_MemEndianGet(v_verite *verite)
{
    const struct platform_state *state = get_platform(verite, 0);

    if (!verite || !verite->software)
        return -1;
    return state ? (int)state->endian : 0;
}

int
v_GetPhysicalPages(v_verite *verite, v_memory *memory)
{
    if (!verite || !verite->software || !memory || !memory->v_addr || !memory->size_bytes)
        return V_PARAM_ERROR;
    if (memory->p_addr && memory->lock_status && memory->num_pages &&
        openspeedy_resolve_host_memory(verite, memory->p_addr[0], memory->size_bytes) == memory->v_addr)
        return V_SUCCESS;
    /* A protected-mode heap address gives no physical page information. */
    return V_LOCK_PAGES_FAILED;
}

int
openspeedy_fifo_reply(v_verite *verite, v_u32 value)
{
    struct platform_state *state = get_platform(verite, 1);

    if (!state)
        return V_ALLOC_ERROR;
    if (state->reply_first + state->reply_count == state->reply_capacity) {
        if (state->reply_first) {
            memmove(state->replies, state->replies + state->reply_first,
                    state->reply_count * sizeof(*state->replies));
            state->reply_first = 0;
        } else {
            unsigned capacity = state->reply_capacity ? 2 * state->reply_capacity : FIFO_OUTPUT_WORDS;
            v_u32 *replies;
            if (capacity > FIFO_WORD_LIMIT)
                return V_CMDLIST_OVERFLOW;
            replies = realloc(state->replies, capacity * sizeof(*replies));
            if (!replies)
                return V_ALLOC_ERROR;
            state->replies = replies;
            state->reply_capacity = capacity;
        }
    }
    state->replies[state->reply_first + state->reply_count++] = value;
    return V_SUCCESS;
}

v_u32
openspeedy_fifo_swap(v_u32 w, unsigned port)
{
    switch (port) {
        case V_BYTE_FIFO_PORT:
            return (w >> 24) | ((w >> 8) & 0x0000ff00UL) | ((w << 8) & 0x00ff0000UL) | (w << 24);
        case V_OTHER_FIFO_PORT:
            return ((w & 0xff00ff00UL) >> 8) | ((w & 0x00ff00ffUL) << 8);
        case V_SHORT_FIFO_PORT:
            return (w << 16) | (w >> 16);
    }
    return w;
}

static void
poll_submission(v_verite *verite, struct platform_state *state)
{
    struct fifo_submission *job = state->first;

    if (!job || VL_QueryCmdBuffer(verite, job->buffer) == V_CMDBUFFER_INUSE)
        return;
    state->first = job->next;
    if (!state->first)
        state->last = NULL;
    (void)VL_DestroyCmdBuffer(job->buffer);
    free(job);
}

v_dmalist_entry *
V_CurrentRequest(v_verite *verite)
{
    struct platform_state *state = get_platform(verite, 0);

    if (!state)
        return NULL;
    poll_submission(verite, state);
    return state->first ? state->first->token : NULL;
}

int
V_ReadFifoStatus(v_verite *verite)
{
    struct platform_state *state = get_platform(verite, 0);
    unsigned valid = 0;

    if (!verite || !verite->software)
        return -1;
    if (state) {
        poll_submission(verite, state);
        valid = state->reply_count < FIFO_OUTPUT_WORDS ? state->reply_count : FIFO_OUTPUT_WORDS;
    }
    /* The little-endian FIFO status word holds InputFree then OutputValid. */
    return (valid << 8) | FIFO_INPUT_WORDS;
}

v_u32
V_ReadData(v_verite *verite, v_u32 *data, v_u32 len, v_byte_swap port)
{
    struct platform_state *state = get_platform(verite, 0);
    unsigned char *dest = (unsigned char *)data;
    v_u32 copied = 0;

    if (!state || !data || (unsigned)port > 3)
        return 0;
    while (copied < len) {
        v_u32 word;
        unsigned take;
        if (!state->reply_count) {
            const struct fifo_submission *before = state->first;
            if (!state->first)
                break;
            poll_submission(verite, state);
            if (!state->reply_count) {
                if (state->first == before)
                    break;
                continue;
            }
        }
        word = openspeedy_fifo_swap(state->replies[state->reply_first++], (unsigned)port);
        if (--state->reply_count == 0)
            state->reply_first = 0;
        take = (unsigned)(len - copied < 4 ? len - copied : 4);
        memcpy(dest + copied, &word, take);
        copied += take;
    }
    return copied;
}

struct state_packet {
    v_u16 command;
    int (*apply)(v_cmdbuffer *, v_u32);
};

static int
record_alpha_threshold(v_cmdbuffer *buffer, v_u32 value)
{
    return value <= UCHAR_MAX ? VL_SetAlphaThreshold(buffer, (v_u8)value) : V_PARAM_ERROR;
}

static int
record_pattern_length(v_cmdbuffer *buffer, v_u32 value)
{
    return value < 32 ? VL_SetPatLength(buffer, value + 1) : V_PARAM_ERROR;
}

static int
record_chroma_color(v_cmdbuffer *buffer, v_u32 value)
{
    return VL_SetChromaColor(buffer, value >> 16, V_PIXFMT_565);
}

static int
record_chroma_mask(v_cmdbuffer *buffer, v_u32 value)
{
    return VL_SetChromaMask(buffer, value >> 16, V_PIXFMT_565);
}

static const struct state_packet packet_states[] = {
    { V_FIFO_SRCBASE, VL_SetSrcBase },
    { V_FIFO_DSTBASE, VL_SetDstBase },
    { V_FIFO_DSTFMT, VL_SetDstFmt },
    { V_FIFO_PMASK, VL_SetPMask },
    { V_FIFO_PAT, VL_SetPat },
    { V_FIFO_PATOFFSET, VL_SetPatOffset },
    { V_FIFO_SCISSORX, VL_SetScissorX },
    { V_FIFO_SCISSORY, VL_SetScissorY },
    { V_FIFO_ZBASE, VL_SetZBase },
    { V_FIFO_DITHEROFFSET, VL_SetDitherOffset },
    { V_FIFO_FGCOLORARGB, VL_SetFGColorARGB },
    { V_FIFO_BGCOLORARGB, VL_SetBGColorARGB },
    { V_FIFO_FOGCOLORRGB, VL_SetFogColorRGB },
    { V_FIFO_DSTCOLORARGB, VL_SetDstColorARGB },
    { V_FIFO_CHROMACOLOR, record_chroma_color },
    { V_FIFO_CHROMAMASK, record_chroma_mask },
    { V_FIFO_ALPHATHRESHOLD, record_alpha_threshold },
    { V_FIFO_UMULTIPLIER, VL_SetUMultiplier },
    { V_FIFO_VMULTIPLIER, VL_SetVMultiplier },
    { V_FIFO_SOFFSET, VL_SetSOffset },
    { V_FIFO_TOFFSET, VL_SetTOffset },
    { V_FIFO_SRCFMT, VL_SetSrcFmt },
    { V_FIFO_SRCFUNC, VL_SetSrcFunc },
    { V_FIFO_SRCFILTER, VL_SetSrcFilter },
    { V_FIFO_SRCCOLORNOPAD, VL_SetSrcColorNoPad },
    { V_FIFO_SWAPUV, VL_SetSwapUV },
    { V_FIFO_CHROMAKEY, VL_SetChromaKey },
    { V_FIFO_ZSCISSOR, VL_SetZScissorEnable },
    { V_FIFO_SRCBGR, VL_SetSrcBGR },
    { V_FIFO_UMASK, VL_SetUMask },
    { V_FIFO_VMASK, VL_SetVMask },
    { V_FIFO_SRCSTRIDE, VL_SetSrcStride },
    { V_FIFO_DSTSTRIDE, VL_SetDstStride },
    { V_FIFO_ZSTRIDE, VL_SetZStride },
    { V_FIFO_UCLAMP, VL_SetUClamp },
    { V_FIFO_VCLAMP, VL_SetVClamp },
    { V_FIFO_ALUMODE, VL_SetALUMode },
    { V_FIFO_BLENDSRCFUNC, VL_SetBlendSrcFunc },
    { V_FIFO_BLENDDSTFUNC, VL_SetBlendDstFunc },
    { V_FIFO_ZBUFMODE, VL_SetZBufMode },
    { V_FIFO_ZBUFWRMODE, VL_SetZBufWrMode },
    { V_FIFO_YUV2RGB, VL_SetYUV2RGB },
    { V_FIFO_BLENDENABLE, VL_SetBlendEnable },
    { V_FIFO_DITHERENABLE, VL_SetDitherEnable },
    { V_FIFO_FOGENABLE, VL_SetFogEnable },
    { V_FIFO_DSTRDDISABLE, VL_SetDstRdDisable },
    { V_FIFO_DSTBGR, VL_SetDstBGR },
    { V_FIFO_TRANSPREJECT, VL_SetTranspReject },
    { V_FIFO_PATLENGTHM1, record_pattern_length },
    { V_FIFO_PATENABLE, VL_SetPatEnable },
    { V_FIFO_PATOPAQUE, VL_SetPatOpaque },
    { V_FIFO_Z, VL_SetZ },
    { V_FIFO_A, VL_SetA },
    { V_FIFO_R, VL_SetR },
    { V_FIFO_V, VL_SetV },
    { V_FIFO_G, VL_SetG },
    { V_FIFO_B, VL_SetB },
    { V_FIFO_U, VL_SetU },
    { V_FIFO_F, VL_SetF }
};

static int
record_state(v_cmdbuffer *buffer, v_u32 command, const v_u32 *words, unsigned available, unsigned *length)
{
    unsigned i;

    if (command == V_FIFO_SET_CURRENT_TEXTURE) {
        *length = 5;
        if (available < *length)
            return V_INVALID_CMDLENGTH;
        return VL_SetCurrentTexture(buffer, words[0], words[1], (v_u16)(words[2] >> 16),
                                    (v_u16)words[2], words[3], words[4]);
    }
    if (command == V_FIFO_TEX4PAL) {
        v_u16 palette[16];
        *length = 8;
        if (available < *length)
            return V_INVALID_CMDLENGTH;
        for (i = 0; i < *length; ++i) {
            palette[2 * i] = (v_u16)(words[i] >> 16);
            palette[2 * i + 1] = (v_u16)words[i];
        }
        return VL_Load4BitTexturePalette(buffer, palette);
    }
    *length = 1;
    if (!available)
        return V_INVALID_CMDLENGTH;
    for (i = 0; i < sizeof(packet_states) / sizeof(packet_states[0]); ++i) {
        if (packet_states[i].command == command)
            return packet_states[i].apply(buffer, words[0]);
    }
    return V_NOT_IMPLEMENTED;
}

static unsigned
pixel_port(v_u32 format, v_u32 *bytes)
{
    switch (format) {
        case V_PIXFMT_332:
        case V_PIXFMT_8I:
        case V_PIXFMT_8A:
            *bytes = 1;
            return V_BYTE_FIFO_PORT;
        case V_PIXFMT_565:
        case V_PIXFMT_4444:
        case V_PIXFMT_1555:
            *bytes = 2;
            return V_SHORT_FIFO_PORT;
    }
    *bytes = 0;
    return V_WORD_FIFO_PORT;
}

static int
record_linear_write(v_cmdbuffer *buffer, v_u32 address, v_u32 *pixels, v_u32 format,
                    v_u32 bytes, v_u32 pitch, v_u32 x, v_u32 byte_count)
{
    v_u32 first = pitch - x * bytes;
    int result;

    if (byte_count <= first)
        return VL_FIFO_MemWrite(buffer, address, pixels, format, byte_count / bytes);
    if (x) {
        result = VL_FIFO_MemWrite(buffer, address, pixels, format, first / bytes);
        if (result != V_SUCCESS)
            return result;
        address += first;
        pixels = (v_u32 *)((v_u8 *)pixels + first);
        byte_count -= first;
    }
    if (byte_count >= pitch) {
        v_u32 span = byte_count / pitch * pitch;
        result = VL_FIFO_MemWriteRect(buffer, address, pitch, pixels, format, pitch,
                                    pitch / bytes, span / pitch);
        if (result != V_SUCCESS)
            return result;
        address += span;
        pixels = (v_u32 *)((v_u8 *)pixels + span);
        byte_count -= span;
    }
    return byte_count ? VL_FIFO_MemWrite(buffer, address, pixels, format, byte_count / bytes) : V_SUCCESS;
}

static int
record_memory(v_cmdbuffer *buffer, unsigned opcode, const v_u32 *words, unsigned available,
              unsigned *consumed)
{
    const unsigned header = opcode == V_FIFO_MEM_WRITE ? 2 : 4;
    v_u32 address, row_bytes, height, pitch, format, linebytes, x, bytes, words_per_row;
    v_u32 *pixels;
    unsigned n, i, port;
    int result;

    if (available < header)
        return V_INVALID_CMDLENGTH;
    address = words[0];
    pitch = opcode == V_FIFO_MEM_WRITE ? 0 : words[1];
    row_bytes = opcode == V_FIFO_MEM_WRITE ? words[1] : words[2];
    height = opcode == V_FIFO_MEM_WRITE ? 1 : words[3];
    if (row_bytes > FIFO_WORD_LIMIT * sizeof(v_u32) || height > FIFO_WORD_LIMIT)
        return V_INVALID_CMDLENGTH;
    words_per_row = (row_bytes + 3u) / sizeof(v_u32);
    if (opcode == V_FIFO_MEM_CLEAR_RECT) {
        n = 1;
    } else {
        if (height && words_per_row > (available - header) / height)
            return V_INVALID_CMDLENGTH;
        n = (unsigned)(words_per_row * height);
    }
    if (n > available - header)
        return V_INVALID_CMDLENGTH;
    *consumed = header + n;
    if (!row_bytes || !height)
        return V_SUCCESS;
    if (!openspeedy_resolve_memory_format(buffer->verite, address, &format, &linebytes, &x))
        return V_PARAM_ERROR;
    if (format == V_PIXFMT_4I_565 || format == V_PIXFMT_4I_4444 || format == V_PIXFMT_4I_1555)
        return openspeedy_queue_fifo_indexed_write(buffer, address, pitch, row_bytes, height,
                                                  words + header, opcode == V_FIFO_MEM_CLEAR_RECT);
    port = pixel_port(format, &bytes);
    if (!bytes || row_bytes % bytes)
        return V_PARAM_ERROR;
    if (opcode == V_FIFO_MEM_CLEAR_RECT)
        return VL_MemFillRect(buffer, address, pitch, words[header], format, row_bytes / bytes, height);

    pixels = malloc(n * sizeof(*pixels));
    if (!pixels)
        return V_ALLOC_ERROR;
    /* FIFO words are in board lane order. VLIB's typed source is host order. */
    for (i = 0; i < n; ++i)
        pixels[i] = openspeedy_fifo_swap(words[header + i], port);
    if (opcode == V_FIFO_MEM_WRITE)
        result = record_linear_write(buffer, address, pixels, format, bytes, linebytes, x, row_bytes);
    else
        result = VL_FIFO_MemWriteRect(buffer, address, pitch, pixels, format,
                                     words_per_row * sizeof(*pixels), row_bytes / bytes, height);
    free(pixels);
    return result;
}

static int
record_sprite(v_cmdbuffer *buffer, const v_u32 *words, unsigned available, unsigned *length)
{
    v_u32 *stream, address, bytes_per_pixel;
    unsigned cursor = 2, port, first, n, i;
    int result, terminated = 0;

    if (available < 3)
        return V_INVALID_CMDLENGTH;
    address = words[0];
    port = pixel_port(words[1], &bytes_per_pixel);
    if (!bytes_per_pixel)
        return V_NOT_IMPLEMENTED;
    while (cursor < available) {
        v_u32 header = words[cursor++];
        unsigned bytes = (unsigned) (header & 0xffffu);
        if (!bytes) {
            terminated = 1;
            break;
        }
        address += header >> 16;
        n = (((unsigned) address & 3u) + bytes + 3u) / 4u;
        if (n > available - cursor)
            return V_INVALID_CMDLENGTH;
        cursor += n;
        address += bytes;
    }
    if (!terminated)
        return V_INVALID_CMDLENGTH;

    stream = malloc((cursor - 2) * sizeof(*stream));
    if (!stream)
        return V_ALLOC_ERROR;
    address = words[0];
    for (first = 2; first < cursor;) {
        v_u32 header = words[first];
        unsigned bytes = (unsigned) (header & 0xffffu);
        stream[first - 2] = header;
        ++first;
        if (!bytes)
            break;
        address += header >> 16;
        n = (((unsigned) address & 3u) + bytes + 3u) / 4u;
        for (i = 0; i < n; ++i)
            stream[first - 2 + i] = openspeedy_fifo_swap(words[first + i], port);
        first += n;
        address += bytes;
    }
    result = VL_FIFO_MemWriteSprite(buffer, words[0], words[1], (cursor - 2) * sizeof(*stream), stream);
    free(stream);
    *length = cursor;
    return result;
}

static int
record_pixel_packet(v_cmdbuffer *buffer, v_u32 token, v_u32 *words, unsigned available, unsigned *length)
{
    unsigned opcode = (unsigned) token & 0xffffu;
    unsigned width, height, area;
    v_u32 count;

    if (opcode == V_FIFO_MEM_WRITE_SPRITE)
        return record_sprite(buffer, words, available, length);
    if (opcode == V_FIFO_PARTICLES) {
        if (!available || words[0] > (available - 1) / 4)
            return V_INVALID_CMDLENGTH;
        count = words[0];
        *length = (unsigned) count * 4 + 1;
        return VL_FIFO_Particles(buffer, count, words + 1);
    }
    if (opcode == V_FIFO_QSPAN) {
        unsigned cursor = 4;
        while (cursor < available && words[cursor] != 0x80000000ul) {
            if (available - cursor < 6)
                return V_INVALID_CMDLENGTH;
            cursor += 6;
        }
        if (cursor >= available)
            return V_INVALID_CMDLENGTH;
        *length = cursor + 1;
        return VL_FIFO_QSpan(buffer, (cursor - 4) / 6, words);
    }

    *length = opcode == V_FIFO_WARP ? 4 : 6;
    if (available < *length)
        return V_INVALID_CMDLENGTH;
    width = (unsigned) (words[1] >> 16);
    height = (unsigned) (words[1] & 0xffffu);
    if (width && height > (available - *length) / width)
        return V_INVALID_CMDLENGTH;
    area = width * height;
    if (opcode == V_FIFO_WARP) {
        if (area > (available - *length) / 2)
            return V_INVALID_CMDLENGTH;
        *length += area * 2;
        return VL_FIFO_Warp(buffer, (v_u16) (words[0] >> 16), (v_u16) words[0],
                            (v_u16) width, (v_u16) height, words[2], words[3], words + 4);
    }
    *length += area;
    return VL_FIFO_Composite_Rect(buffer, (v_u16) (token >> 16), (v_u16) (words[0] >> 16), (v_u16) words[0],
                                  (v_u16) width, (v_u16) height, words[2], words[3], words[4], words[5], words + 6);
}

static int
record_vertices(v_cmdbuffer *buffer, v_u32 command, v_u32 *words, unsigned available, unsigned *length)
{
    const unsigned opcode = (unsigned)(command & 0xffffu);
    const unsigned type = (unsigned)(command >> 16);
    unsigned size, vertices, header = 0;
    v_u32 count = 0;
    v_u32 *data;

    if (opcode == V_FIFO_INTLINE || opcode == V_FIFO_INTPOLYLINE) {
        if (type > 1)
            return V_PARAM_ERROR;
        size = 1;
    } else {
        size = (unsigned)VL_VertexSize(type) / sizeof(*words);
        if (!size)
            return V_PARAM_ERROR;
    }

    switch (opcode) {
        case V_FIFO_POLYLINE:
        case V_FIFO_INTPOLYLINE:
        case V_FIFO_TRISTRIP:
        case V_FIFO_TRIFAN:
            if (!available || words[0] > FIFO_WORD_LIMIT)
                return V_INVALID_CMDLENGTH;
            header = 1;
            count = words[0];
            vertices = (unsigned)count;
            if (opcode != V_FIFO_TRIFAN)
                vertices += opcode == V_FIFO_TRISTRIP ? 2 : 1;
            break;
        case V_FIFO_RECTANGLE:
            header = 2;
            vertices = 1;
            break;
        case V_FIFO_SQUARE:
            header = 1;
            /* Fall through. */
        case V_FIFO_DOT:
            vertices = 1;
            break;
        case V_FIFO_TRIANGLE:
            vertices = 3;
            break;
        default:
            vertices = 2;
            break;
    }
    if (header > available || vertices > (available - header) / size)
        return V_INVALID_CMDLENGTH;
    *length = header + vertices * size;
    data = words + header;

    switch (opcode) {
        case V_FIFO_DOT: return VL_Dot(buffer, type, data);
        case V_FIFO_LINE: return VL_Line(buffer, type, data);
        case V_FIFO_POLYLINE: return VL_Polyline(buffer, type, count, data);
        case V_FIFO_INTLINE:
            return VL_IntLine(buffer, type, (v_u16)(data[0] >> 16), (v_u16)data[0],
                              (v_u16)(data[1] >> 16), (v_u16)data[1]);
        case V_FIFO_INTPOLYLINE: return VL_IntPolyline(buffer, type, count, data);
        case V_FIFO_AALINE: return VL_AALine(buffer, type, data);
        case V_FIFO_SPAN: return VL_Span(buffer, type, data);
        case V_FIFO_SQUARE: return VL_Square(buffer, type, words[0], data);
        case V_FIFO_RECTANGLE: return VL_Rectangle(buffer, type, words[0], words[1], data);
        case V_FIFO_TRIANGLE: return VL_Triangle(buffer, type, data);
        case V_FIFO_AAEDGE: return VL_AAEdge(buffer, type, data, data + size);
        case V_FIFO_TRISTRIP: return VL_Tristrip(buffer, type, count, data);
        case V_FIFO_TRIFAN: return VL_Trifan(buffer, type, count, data);
    }
    return V_NOT_IMPLEMENTED;
}

static int
record_fixed_geometry(v_cmdbuffer *buffer, unsigned opcode, v_u32 *data, unsigned available, unsigned *length)
{
    if (opcode == V_FIFO_AFFINE) {
        *length = 10;
        if (available < *length)
            return V_INVALID_CMDLENGTH;
        return VL_Affine(buffer, data[0], data[1], data[2], data[3], data[4], data[5],
                         data[6], data[7], data[8], data[9]);
    }
    *length = opcode == V_FIFO_BITBLT ? 3 : 2;
    if (available < *length)
        return V_INVALID_CMDLENGTH;
    if (opcode == V_FIFO_BITBLT)
        return VL_Bitblt(buffer, (v_u16)(data[0] >> 16), (v_u16)data[0], (v_u16)(data[1] >> 16),
                         (v_u16)data[1], (v_u16)(data[2] >> 16), (v_u16)data[2]);
    return VL_Bitfill(buffer, (v_u16)(data[0] >> 16), (v_u16)data[0],
                      (v_u16)(data[1] >> 16), (v_u16)data[1]);
}

static int
record_timer(v_cmdbuffer *buffer, v_u32 command)
{
    unsigned timer = (unsigned)(command >> 24);

    if (timer >= 32)
        return V_PARAM_ERROR;
    switch ((command >> 16) & 0xffu) {
        case 0: return timer ? V_PARAM_ERROR : VL_TimerResetAll(buffer);
        case 1: return VL_TimerStart(buffer, timer);
        case 2: return VL_TimerStop(buffer, timer);
        case 3: return openspeedy_queue_fifo_timer_read(buffer, timer);
    }
    return V_PARAM_ERROR;
}

int
openspeedy_decode_fifo(v_cmdbuffer *buffer, v_u32 *words, unsigned count)
{
    unsigned cursor = 0;

    if (!buffer || (count && !words) || count > FIFO_WORD_LIMIT)
        return V_PARAM_ERROR;

    while (cursor < count) {
        const v_u32 command = words[cursor++];
        const unsigned opcode = (unsigned)(command & 0xffff);
        unsigned length = 0;
        int result;

        if (command == V_FIFO_CONTEXT_INIT) {
            result = VL_ContextInit(buffer);
        } else if (command == V_FIFO_DISPLAY) {
            if (cursor == count)
                return V_INVALID_CMDLENGTH;
            result = VL_SetDisplayBase(buffer, words[cursor]);
            length = 1;
        } else if (command == V_FIFO_STEREO_DISPLAY) {
            if (count - cursor < 2)
                return V_INVALID_CMDLENGTH;
            result = VL_SetStereoDisplayBase(buffer, words[cursor + 1], words[cursor]);
            length = 2;
        } else if (command == V_FIFO_WAIT_DISPLAY_SWITCH) {
            result = VL_WaitForDisplaySwitch(buffer);
        } else if (command == V_FIFO_SYNC_AND_RESPOND) {
            result = VL_Sync(buffer);
        } else if (command == V_FIFO_MEM_WRITE || command == V_FIFO_MEM_WRITE_RECT || command == V_FIFO_MEM_CLEAR_RECT) {
            result = record_memory(buffer, opcode, words + cursor, count - cursor, &length);
        } else if (command == V_FIFO_MEM_READ || command == V_FIFO_MEM_READ_RECT) {
            length = command == V_FIFO_MEM_READ ? 2 : 4;
            if (count - cursor < length)
                return V_INVALID_CMDLENGTH;
            if (length == 2)
                result = openspeedy_queue_fifo_memory_read(buffer, words[cursor], 0, words[cursor + 1], 1, 1);
            else
                result = openspeedy_queue_fifo_memory_read(buffer, words[cursor], words[cursor + 1],
                                                          words[cursor + 2], words[cursor + 3], 0);
        } else if (command == V_FIFO_MEM_WRITE_SPRITE || command == V_FIFO_WARP || opcode == V_FIFO_COMPOSITE_RECT
                   || command == V_FIFO_PARTICLES || command == V_FIFO_QSPAN) {
            result = record_pixel_packet(buffer, command, words + cursor, count - cursor, &length);
        } else if (opcode >= V_FIFO_DOT && opcode <= V_FIFO_TRIFAN) {
            result = record_vertices(buffer, command, words + cursor, count - cursor, &length);
        } else if (command == V_FIFO_AFFINE || command == V_FIFO_BITBLT || command == V_FIFO_BITFILL) {
            result = record_fixed_geometry(buffer, opcode, words + cursor, count - cursor, &length);
        } else if (opcode == V_FIFO_TIMER_FUNCS) {
            result = record_timer(buffer, command);
        } else if (command == V_FIFO_FRAME_MARKER_CMD) {
            if (count - cursor < 2)
                return V_INVALID_CMDLENGTH;
            if (words[cursor] != V_FIFO_FRAME_MARKER_PATTERN)
                return V_PARAM_ERROR;
            result = VL_FrameMarker(buffer, (int)words[cursor + 1]);
            length = 2;
        } else if (command == V_FIFO_PALETTE) {
            v_u32 range;
            if (cursor == count)
                return V_INVALID_CMDLENGTH;
            range = words[cursor];
            length = (range & 0xffffu) + 1u;
            if (length > count - cursor)
                return V_INVALID_CMDLENGTH;
            result = length == 1 ? V_SUCCESS : VL_SetPalette(buffer, (v_u16)(range >> 16),
                                                            (v_u16)range, words + cursor + 1);
        } else if (command == V_FIFO_TRI_FILL) {
            if (count - cursor < 6)
                return V_INVALID_CMDLENGTH;
            result = VL_TriangleFill(buffer, words[cursor], words[cursor + 1], words[cursor + 2],
                                     words[cursor + 3], words[cursor + 4], words[cursor + 5]);
            length = 6;
        } else if ((opcode & 0xf000) != 0 && command <= 0xffff) {
            result = record_state(buffer, command, words + cursor, count - cursor, &length);
        } else {
            return V_NOT_IMPLEMENTED;
        }

        if (result != V_SUCCESS)
            return result;
        cursor += length;
    }
    return V_SUCCESS;
}

struct fifo_stream {
    v_u32 *words;
    unsigned count, capacity;
};

static int
append_fifo_words(struct fifo_stream *stream, const v_u32 *input, unsigned n, unsigned port)
{
    unsigned i;

    if (n > FIFO_WORD_LIMIT - stream->count)
        return V_INVALID_CMDLENGTH;
    if (n > stream->capacity - stream->count) {
        unsigned required = stream->count + n;
        unsigned capacity = stream->capacity ? stream->capacity : 32;
        v_u32 *words;

        while (capacity < required)
            capacity *= 2;
        words = realloc(stream->words, capacity * sizeof(*words));
        if (!words)
            return V_ALLOC_ERROR;
        stream->words = words;
        stream->capacity = capacity;
    }
    for (i = 0; i < n; ++i)
        stream->words[stream->count++] = openspeedy_fifo_swap(input[i], port);
    return V_SUCCESS;
}

static int
snapshot_fifo(v_verite *verite, v_u32 first, v_u32 last, int registered, struct fifo_stream *stream)
{
    const unsigned slots = 2 * V_MAX_DMALIST_SIZE;
    v_u32 *seen = calloc(slots, sizeof(*seen));
    v_u32 cursor = first;
    unsigned steps;
    int result = V_INVALID_CMDADDRESS;

    if (!seen)
        return V_ALLOC_ERROR;
    for (steps = 0; steps < V_MAX_DMALIST_SIZE; ++steps) {
        const v_dmalist_entry *entry;
        const v_u32 *input;
        unsigned index, words, port;
        v_u32 address, length;

        if (!cursor || (cursor & 3u))
            break;
        index = (unsigned)(((cursor >> 3) ^ (cursor >> 15)) % slots);
        while (seen[index] && seen[index] != cursor)
            index = (index + 1) % slots;
        if (seen[index])
            break;
        seen[index] = cursor;

        if (registered) {
            entry = openspeedy_resolve_host_memory(verite, cursor, sizeof(*entry));
            if (!entry)
                break;
        } else {
            if (last && (cursor < first || cursor > last || (cursor - first) % sizeof(*entry)))
                break;
            entry = (const v_dmalist_entry *)cursor;
        }
        address = (v_u32)entry->addr;
        length = entry->length;
        if (cursor == last) {
            result = length == FIFO_LINK_BIT && !address ? V_SUCCESS : V_INVALID_DMALASTCMD;
            break;
        }
        if (length == FIFO_LINK_BIT) {
            if (!address) {
                result = last ? V_INVALID_DMALASTCMD : V_SUCCESS;
                break;
            }
            cursor = address;
            continue;
        }
        if (length & ~(V_DMALENGTH_BITS | 3ul)) {
            result = V_INVALID_CMDLENGTH;
            break;
        }
        words = (unsigned)((length & V_DMALENGTH_BITS) / sizeof(v_u32));
        if (!words) {
            result = V_INVALID_CMDLENGTH;
            break;
        }
        if (!address || (address & 3u) || cursor > ULONG_MAX - sizeof(*entry))
            break;
        input = registered ? openspeedy_resolve_host_memory(verite, address, words * sizeof(*input))
                           : (const v_u32 *)address;
        if (!input)
            break;
        port = (unsigned)(length & 3u);
        result = append_fifo_words(stream, input, words, port);
        if (result != V_SUCCESS)
            break;
        result = V_INVALID_CMDADDRESS;
        cursor += sizeof(*entry);
    }
    free(seen);
    return result;
}

int
openspeedy_dump_fifo_descriptors(v_verite *verite, v_u32 address, FILE *file)
{
    struct fifo_stream stream = {0};
    int result = snapshot_fifo(verite, address, 0, verite != NULL, &stream);
    unsigned i;

    if (result == V_SUCCESS && file) {
        for (i = 0; i < stream.count; ++i) {
            if (fprintf(file, "%08lX\n", stream.words[i]) < 0) {
                result = V_PARAM_ERROR;
                break;
            }
        }
    }
    free(stream.words);
    return result;
}

static int
issue_packets(v_verite *verite, v_dmalist_entry *first, v_dmalist_entry *last,
              v_physaddr physical_first, v_physaddr physical_last, int async)
{
    const v_u32 begin = (v_u32)first, end = (v_u32)last;
    struct fifo_stream stream = {0};
    int registered = physical_first != 0;
    v_cmdbuffer *buffer;
    int result;

    if (!verite || !verite->software || !first || !last || ((begin | end) & 3u)
        || registered != (physical_last != 0))
        return V_INVALID_CMDADDRESS;
    if (registered) {
        if (openspeedy_resolve_host_memory(verite, physical_first, sizeof(*first)) != first
            || openspeedy_resolve_host_memory(verite, physical_last, sizeof(*last)) != last)
            return V_INVALID_CMDADDRESS;
    } else if (end < begin || (end - begin) % sizeof(*first)
               || (end - begin) / sizeof(*first) >= V_MAX_DMALIST_SIZE) {
        return V_INVALID_CMDADDRESS;
    }
    result = snapshot_fifo(verite, registered ? physical_first : begin,
                           registered ? physical_last : end, registered, &stream);
    if (result != V_SUCCESS || !stream.count) {
        free(stream.words);
        return result;
    }
    buffer = VL_CreateCmdBuffer(verite, 0, stream.count * 32);
    if (!buffer) {
        free(stream.words);
        return V_ALLOC_ERROR;
    }
    result = openspeedy_decode_fifo(buffer, stream.words, stream.count);
    free(stream.words);
    if (result == V_SUCCESS && async) {
        struct platform_state *state = get_platform(verite, 1);
        struct fifo_submission *job = state ? malloc(sizeof(*job)) : NULL;
        if (job) {
            result = VL_IssueCmdBufferAsync(verite, buffer);
            if (result == V_SUCCESS) {
                job->buffer = buffer;
                job->token = physical_first ? (v_dmalist_entry *)physical_first : first;
                job->next = NULL;
                if (state->last)
                    state->last->next = job;
                else
                    state->first = job;
                state->last = job;
                return V_SUCCESS;
            }
            free(job);
        } else {
            result = V_ALLOC_ERROR;
        }
    } else if (result == V_SUCCESS) {
        result = VL_IssueCmdBuffer(verite, buffer);
    }
    (void)VL_DestroyCmdBuffer(buffer);
    return result;
}

int
V_IssueCommandsFIFO(v_verite *verite, v_dmalist_entry *first, v_dmalist_entry *last)
{
    return issue_packets(verite, first, last, 0, 0, 0);
}

int
V_IssueCommandsDMA(v_verite *verite, v_dmalist_entry *first, v_physaddr physical_first,
                   v_dmalist_entry *last, v_physaddr physical_last)
{
    return issue_packets(verite, first, last, physical_first, physical_last, 0);
}

int
V_IssueCommandsDMAAsync(v_verite *verite, v_dmalist_entry *first, v_physaddr physical_first,
                        v_dmalist_entry *last, v_physaddr physical_last)
{
    return issue_packets(verite, first, last, physical_first, physical_last, 1);
}
