/* SPDX-License-Identifier: MIT */
#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <openverite/primitive.h>
#include <vlib/vlib.h>

#include "platform.h"

#if ULONG_MAX != 0xffffffffUL || INT_MAX != 2147483647 || USHRT_MAX != 65535
#error OpenSpeedy3D requires the 32-bit DOS integer layout.
#endif

typedef char dos_context_size[sizeof(v_verite) == 204 ? 1 : -1];
typedef char dos_context_dma_offset[offsetof(v_verite, useDMA) == 132 ? 1 : -1];
typedef char dos_buffer_size[sizeof(v_cmdbuffer) == 80 ? 1 : -1];
typedef char dos_buffer_callback_offset[offsetof(v_cmdbuffer, pfnCallBack) == 4 ? 1 : -1];
typedef char dos_surface_size[sizeof(v_surface) == 72 ? 1 : -1];
typedef char dos_surface_clamp_offset[offsetof(v_surface, clamp) == 44 ? 1 : -1];

enum command_kind {
    COMMAND_CONTEXT_INIT,
    COMMAND_INSTALL_DESTINATION,
    COMMAND_INSTALL_TEXTURE,
    COMMAND_INSTALL_DEPTH,
    COMMAND_DEPTH_MODE,
    COMMAND_DEPTH_WRITE,
    COMMAND_DEPTH_VALUE,
    COMMAND_UPLOAD,
    COMMAND_SOURCE_FUNCTION,
    COMMAND_FILL,
    COMMAND_FOREGROUND,
    COMMAND_ALPHA,
    COMMAND_BLEND_ENABLE,
    COMMAND_BLEND_SRC,
    COMMAND_BLEND_DST,
    COMMAND_RENDER_SETTING,
    COMMAND_BLIT,
    COMMAND_TRIANGLE,
    COMMAND_SEGMENT,
    COMMAND_SYNC,
    COMMAND_FRAME_MARKER,
    COMMAND_TIMER_RESET,
    COMMAND_TIMER_START,
    COMMAND_TIMER_STOP,
    COMMAND_TIMER_READ,
    COMMAND_FOREGROUND_CHANNEL,
    COMMAND_DISPLAY,
    COMMAND_SWAP,
    COMMAND_SET_PALETTE,
    COMMAND_WAIT_DISPLAY,
    COMMAND_TEXTURE_FORMAT,
    COMMAND_DESTINATION_FORMAT,
    COMMAND_SURFACE_STRIDE,
    COMMAND_CLAMP_AXIS,
    COMMAND_CURRENT_TEXTURE,
    COMMAND_BIT_FILL,
    COMMAND_BIT_COPY,
    COMMAND_RAW_FIFO,
    COMMAND_FIFO_READ,
    COMMAND_FIFO_INDEX_READ,
    COMMAND_FIFO_INDEX_WRITE,
    COMMAND_TEXTURE_PALETTE,
    COMMAND_WARP,
    COMMAND_STEREO_EVEN,
    COMMAND_STEREO_ODD,
    COMMAND_COMPOSITE,
    COMMAND_PARTICLES,
    COMMAND_QSPANS,
    COMMAND_SPRITE
};

struct fill_region {
    unsigned x, y, width, height;
    v_u16 pixel;
    v_u16 *pixels;
};

struct pixel_rectangle {
    ov_blit bounds;
    unsigned fg, bg, pattern, enabled, opaque, length, offset;
};

struct fifo_index_transfer {
    v_u16 *plane;
    v_u32 *words;
    v_u32 pattern;
    unsigned start, pitch, rows, row_bytes, width, plane_pitch;
};

struct render_command {
    enum command_kind kind;
    v_surface *surface;
    unsigned flags;
    union {
        struct fill_region fill;
        struct {
            unsigned x, y, width, height;
            v_u16 *pixels, *target;
        } upload;
        struct {
            ov_texture_binding binding;
            unsigned bgr, no_pad;
            v_u16 palette[16];
        } texture;
        struct {
            enum ov_render_setting kind;
            unsigned value;
        } render;
        struct {
            ov_blit operation;
            v_u16 *plane;
        } blit;
        unsigned setting;
        struct {
            unsigned umask, vmask, umult, vmult;
        } coordinates;
        struct {
            unsigned start, count;
            v_u32 *colors;
        } palette;
        ov_triangle triangle;
        struct pixel_rectangle rectangle;
        v_u16 texture_palette[16];
        ov_warp warp;
        ov_composite composite;
        struct { void *data; unsigned count; } stream;
        struct {
            v_u16 *plane;
            void *stream;
            unsigned bytes, address, offset, capacity, pixel_bytes;
        } sprite;
        struct { unsigned first, count; } raw;
        struct {
            const v_u16 *plane;
            unsigned start, rows, row_bytes, width, pixel_bytes;
        } read;
        struct fifo_index_transfer index;
    } args;
};

struct render_timer {
    clock_t started, elapsed;
    int running;
};

struct openspeedy3d_context {
    v_cmdbuffer *buffers;
    v_surface *surfaces;
    v_surface *destination;
    v_surface *texture;
    v_surface *depth;
    v_surface *display, *display_odd;
    v_u32 palette[256];
    v_u16 texture_palette[16];
    v_u32 next_board_address, next_bus_address;
    struct openspeedy_memory *memory;
    unsigned destination_mask, texture_mask, display_mask, display_odd_mask;
    int next_eye_odd;
    unsigned texture_format, destination_format;
    unsigned clamp;
    unsigned src_func;
    unsigned z_mode, z_write, z_value;
    ov_color_state color;
    struct openspeedy3d_cmdbuffer *pending_head, *pending_tail;
    unsigned active_callbacks;
    unsigned frame;
    struct render_timer timers[32];
};

struct openspeedy3d_cmdbuffer {
    v_cmdbuffer public;
    struct openspeedy3d_context *owner;
    v_cmdbuffer *next;
    struct render_command *commands;
    size_t count;
    size_t capacity;
    unsigned raw_capacity, raw_count;
    unsigned dma_capacity, dma_count;
    v_memory command_memory, dma_memory;
    struct openspeedy3d_cmdbuffer *pending_next;
    int completion, pending, in_callback;
};

static int finish_submissions(struct openspeedy3d_context *context);
static int execute_submission(struct openspeedy3d_cmdbuffer *buffer);

#define COMMAND_BORROWED 0x80000000u
#define RAW_WORD_LIMIT 65536u

struct openspeedy3d_surface {
    v_surface public;
    struct openspeedy3d_context *owner;
    v_surface *next, *descriptor;
    struct openspeedy3d_surface *registry_next, *backing;
    v_u16 *storage, *pixels, *back, *depth;
    unsigned mask, format;
    unsigned width, height;
    v_u16 palette[16];
    size_t references;
};

static struct openspeedy3d_surface *surfaces;
static struct openspeedy_memory *registered_memory;

struct openspeedy_memory {
    v_memory public;
    struct openspeedy_memory *next, *registered_next;
    v_verite *verite;
    v_u32 bus_address, *pages;
    v_u32 *allocation;
};

static struct openspeedy_memory *
find_memory(v_verite *verite, const v_memory *memory)
{
    struct openspeedy_memory *entry;

    if (!verite || !verite->software)
        return NULL;
    for (entry = verite->software->memory; entry; entry = entry->next)
        if (&entry->public == memory)
            return entry;
    return NULL;
}

v_memory *
VL_AllocMemoryObject(v_verite *verite, v_u32 *address, v_u32 bytes)
{
    struct openspeedy_memory *entry;

    if (!verite || !verite->software || !address || !bytes)
        return NULL;
    entry = calloc(1, sizeof(*entry));
    if (!entry)
        return NULL;
    entry->public.v_addr = address;
    entry->public.size_bytes = bytes;
    entry->public.contiguous = V_LOCK_CONTIGUOUS;
    entry->public.lock_status = 0x102;
    entry->next = verite->software->memory;
    verite->software->memory = entry;
    entry->registered_next = registered_memory;
    entry->verite = verite;
    registered_memory = entry;
    return &entry->public;
}

int
VL_LockPages(v_verite *verite, v_memory *memory)
{
    struct openspeedy_memory *entry = find_memory(verite, memory);
    v_u32 next, i, count, page_offset;

    if (!entry || !memory->v_addr || !memory->size_bytes || memory->size_bytes >= 0x7fffe000ul)
        return V_PARAM_ERROR;
    if (entry->pages)
        return V_SUCCESS;
    next = verite->software->next_bus_address;
    page_offset = (v_u32) memory->v_addr & 4095ul;
    count = (page_offset + memory->size_bytes + 4095ul) / 4096ul;
    if (count > (0xfffffffful - next) / 4096ul)
        return V_LOCK_PAGES_FAILED;
    entry->pages = malloc(count * sizeof(*entry->pages));
    if (!entry->pages)
        return V_ALLOC_ERROR;
    for (i = 0; i < count; ++i)
        entry->pages[i] = next + i * 4096ul;
    entry->bus_address = next + page_offset;
    entry->pages[0] = entry->bus_address;
    memory->p_addr = entry->pages;
    memory->num_pages = count;
    memory->lock_status = 0x101;
    verite->software->next_bus_address = next + count * 4096ul;
    return V_SUCCESS;
}

void
VL_UnlockPages(v_verite *verite, v_memory *memory)
{
    struct openspeedy_memory *entry = find_memory(verite, memory);

    if (entry) {
        free(entry->pages);
        entry->pages = NULL;
        entry->bus_address = 0;
        memory->p_addr = NULL;
        memory->num_pages = 0;
        memory->lock_status = 0x102;
    }
}

void
VL_FreeMemoryObject(v_verite *verite, v_memory *memory)
{
    struct openspeedy_memory *entry = find_memory(verite, memory);
    struct openspeedy_memory **link;

    if (!entry)
        return;
    VL_UnlockPages(verite, memory);
    link = &verite->software->memory;
    while (*link != entry)
        link = &(*link)->next;
    *link = entry->next;
    link = &registered_memory;
    while (*link != entry)
        link = &(*link)->registered_next;
    *link = entry->registered_next;
    free(entry->allocation);
    free(entry);
}

v_memory *
VL_AllocLockedMem(v_verite *verite, v_u32 bytes)
{
    v_u32 *address;
    v_memory *memory;

    if (!verite || !verite->software || !bytes)
        return NULL;
    address = malloc(bytes);
    if (!address)
        return NULL;
    memory = VL_AllocMemoryObject(verite, address, bytes);
    if (!memory) {
        free(address);
        return NULL;
    }
    find_memory(verite, memory)->allocation = address;
    if (VL_LockPages(verite, memory) != V_SUCCESS) {
        VL_FreeMemoryObject(verite, memory);
        return NULL;
    }
    return memory;
}

int
VL_FreeLockedMem(v_verite *verite, v_memory *memory)
{
    struct openspeedy_memory *entry = find_memory(verite, memory);

    if (!entry || !entry->allocation)
        return V_PARAM_ERROR;
    VL_FreeMemoryObject(verite, memory);
    return V_SUCCESS;
}

void *
openspeedy_resolve_host_memory(v_verite *verite, v_physaddr address, v_u32 bytes)
{
    struct openspeedy_memory *entry;

    if (!verite || !verite->software || !bytes)
        return NULL;
    for (entry = verite->software->memory; entry; entry = entry->next) {
        if (entry->pages && address >= entry->bus_address && bytes <= entry->public.size_bytes
            && address - entry->bus_address <= entry->public.size_bytes - bytes)
            return (unsigned char *) entry->public.v_addr + (address - entry->bus_address);
    }
    return NULL;
}

v_u32
VL_GetDMAEntries(v_memory *memory, v_u32 *address, v_u32 words)
{
    v_u32 offset = (v_u32) address - (v_u32) (memory ? memory->v_addr : NULL);

    if (!address || !words)
        return 0;
    if (!memory)
        return 1;
    return offset <= memory->size_bytes && words <= (memory->size_bytes - offset) / 4ul;
}

static struct openspeedy3d_cmdbuffer *
buffer_state(v_cmdbuffer *buffer)
{
    return (struct openspeedy3d_cmdbuffer *) buffer;
}

static struct openspeedy3d_surface *
surface_state(v_surface *surface)
{
    struct openspeedy3d_surface *entry;

    if (!surface)
        return NULL;
    for (entry = surfaces; entry; entry = entry->registry_next)
        if (entry->descriptor == surface)
            return entry;
    return NULL;
}

v_open_status
V_OpenVerite(v_verite *verite, void *verite_param)
{
    v_open_status status;

    if (!verite)
        return V_OPEN_FAIL_BOARD;
    status = openspeedy_validate_open(verite_param);
    if (status != V_OPEN_OK)
        return status;

    memset(verite, 0, sizeof(*verite));
    verite->software = calloc(1, sizeof(*verite->software));
    if (!verite->software)
        return V_OPEN_FAIL_BOARD;
    ov_color_state_reset(&verite->software->color);
    verite->software->next_board_address = 4096;
    verite->software->next_bus_address = 0x80000000ul;
    return V_OPEN_OK;
}

int
V_CloseVerite(v_verite *verite)
{
    struct openspeedy3d_context *context;

    if (verite == NULL || verite->software == NULL)
        return V_PARAM_ERROR;

    context = verite->software;
    if (context->active_callbacks)
        return V_CMDBUFFER_INUSE;
    (void) finish_submissions(context);
    while (context->buffers != NULL)
        VL_DestroyCmdBuffer(context->buffers);
    while (context->surfaces != NULL)
        VL_DestroySurface(verite, context->surfaces);
    while (context->memory)
        VL_FreeMemoryObject(verite, &context->memory->public);
    openspeedy_platform_close(verite);
    free(context);
    verite->software = NULL;
    return V_SUCCESS;
}

v_cmdbuffer *
VL_CreateCmdBuffer(v_verite *verite, int dmalist_entries, int cmdlist_size)
{
    struct openspeedy3d_cmdbuffer *buffer;
    size_t capacity;

    if (verite == NULL || verite->software == NULL || dmalist_entries < 0 || cmdlist_size < 0)
        return NULL;

    /* Preserve the software queue's slot budget when adding payload fields. */
    capacity = (cmdlist_size == 0 ? V_DEFAULT_CMDLIST_SIZE : (unsigned) cmdlist_size) / 32u;
    if (capacity == 0 || capacity > INT_MAX / sizeof(struct render_command))
        return NULL;

    buffer = calloc(1, sizeof(*buffer));
    if (buffer == NULL)
        return NULL;
    buffer->commands = malloc(capacity * sizeof(*buffer->commands));
    if (buffer->commands == NULL) {
        free(buffer);
        return NULL;
    }

    buffer->public.verite = verite;
    buffer->owner = verite->software;
    buffer->capacity = capacity;
    buffer->raw_capacity = (cmdlist_size ? (unsigned) cmdlist_size : V_DEFAULT_CMDLIST_SIZE) / 4u;
    if (buffer->raw_capacity > RAW_WORD_LIMIT)
        buffer->raw_capacity = RAW_WORD_LIMIT;
    buffer->dma_capacity = dmalist_entries ? (unsigned) dmalist_entries : V_DEFAULT_DMALIST_SIZE;
    if (buffer->dma_capacity > V_MAX_DMALIST_SIZE)
        buffer->dma_capacity = V_MAX_DMALIST_SIZE;
    buffer->next = buffer->owner->buffers;
    buffer->owner->buffers = &buffer->public;
    return &buffer->public;
}

static int
has_room(const struct openspeedy3d_cmdbuffer *buffer, size_t count, unsigned words,
         unsigned entries, int header)
{
    size_t commands = count;
    if (header && !buffer->public.curr_dmacmd_len)
        ++entries;
    if (words && buffer->count && buffer->commands[buffer->count - 1].kind == COMMAND_RAW_FIFO)
        --commands;
    return commands <= buffer->capacity - buffer->count
           && words <= buffer->raw_capacity - buffer->raw_count
           && entries <= buffer->dma_capacity - buffer->dma_count;
}

static struct openspeedy3d_cmdbuffer *
record_with_limits(v_cmdbuffer *cmdbuffer, size_t count, unsigned words, unsigned entries, int header)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);
    struct openspeedy3d_context *context = buffer->owner;
    v_cmdbuffer *candidate, *next;

    if (buffer->pending)
        return NULL;
    if (has_room(buffer, count, words, entries, header))
        return buffer;
    if (!cmdbuffer->pfnCallBack || buffer->in_callback)
        return NULL;
    buffer->in_callback = 1;
    ++context->active_callbacks;
    candidate = cmdbuffer->pfnCallBack(cmdbuffer->verite, cmdbuffer);
    --context->active_callbacks;
    buffer->in_callback = 0;
    for (next = context->buffers; next; next = buffer_state(next)->next) {
        if (next == candidate) {
            buffer = buffer_state(next);
            if (!buffer->pending && !buffer->in_callback && has_room(buffer, count, words, entries, header))
                return buffer;
            break;
        }
    }
    return NULL;
}

static struct openspeedy3d_cmdbuffer *
record_destination(v_cmdbuffer *cmdbuffer, size_t count)
{
    return record_with_limits(cmdbuffer, count, 0, 0, 0);
}

static int
record_error(v_cmdbuffer *cmdbuffer)
{
    return buffer_state(cmdbuffer)->pending ? V_CMDBUFFER_INUSE : V_CMDLIST_OVERFLOW;
}

static struct render_command *
append_command(v_cmdbuffer *cmdbuffer, enum command_kind kind, v_surface *surface)
{
    struct openspeedy3d_cmdbuffer *buffer = record_destination(cmdbuffer, 1);
    struct render_command *command;

    if (!buffer)
        return NULL;
    command = &buffer->commands[buffer->count++];
    command->kind = kind;
    command->surface = surface;
    command->flags = 0;
    if (surface != NULL)
        ++surface_state(surface)->references;
    buffer->completion = V_SUCCESS;
    return command;
}

static int
allocate_raw_words(struct openspeedy3d_cmdbuffer *buffer)
{
    if (!buffer->command_memory.v_addr) {
        v_u32 *memory = calloc(buffer->raw_capacity, sizeof(*memory));
        if (!memory)
            return 0;
        buffer->command_memory.v_addr = memory;
        buffer->command_memory.size_bytes = buffer->raw_capacity * sizeof(*memory);
        buffer->public.cmdMemObj = &buffer->command_memory;
        buffer->public.cmdlist_ptr = memory;
        buffer->public.cmdlist_end_ptr = memory + buffer->raw_capacity;
        buffer->public.max_cmds_in_page = buffer->raw_capacity;
    }
    return 1;
}

static int
allocate_dma_entries(struct openspeedy3d_cmdbuffer *buffer)
{
    if (!buffer->public.dmastart_ptr) {
        v_dmalist_entry *memory = calloc(buffer->dma_capacity + 1, sizeof(*memory));
        if (!memory)
            return 0;
        buffer->dma_memory.v_addr = (v_u32 *) memory;
        buffer->dma_memory.size_bytes = (buffer->dma_capacity + 1) * sizeof(*memory);
        buffer->public.dmaMemObj = &buffer->dma_memory;
        buffer->public.dmastart_ptr = memory;
        buffer->public.dmalist_ptr = memory;
        buffer->public.dmalist_end_ptr = memory + buffer->dma_capacity;
        buffer->public.max_dmalist_entries = buffer->dma_capacity;
        buffer->public.avail_dmalist_entries = buffer->dma_capacity;
    }
    return 1;
}

int
VL_CreateCmdList(v_cmdbuffer *public, int bytes)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(public);
    struct render_command *commands;
    unsigned capacity, raw_capacity;
    v_u32 *new_raw;

    if (!buffer || (bytes && bytes < 32))
        return V_PARAM_ERROR;
    if (buffer->count || buffer->pending)
        return V_CMDBUFFER_INUSE;
    if (!bytes)
        bytes = V_DEFAULT_CMDLIST_SIZE;
    capacity = (unsigned) bytes / 32u;
    raw_capacity = (unsigned) bytes / 4u;
    if (raw_capacity > RAW_WORD_LIMIT || capacity > INT_MAX / sizeof(*commands))
        return V_PARAM_ERROR;
    new_raw = calloc(raw_capacity, sizeof(*new_raw));
    if (!new_raw)
        return V_ALLOC_ERROR;
    commands = realloc(buffer->commands, capacity * sizeof(*commands));
    if (!commands) {
        free(new_raw);
        return V_ALLOC_ERROR;
    }
    free(buffer->command_memory.v_addr);
    buffer->commands = commands;
    buffer->capacity = capacity;
    buffer->raw_capacity = raw_capacity;
    buffer->command_memory.v_addr = new_raw;
    buffer->command_memory.size_bytes = raw_capacity * sizeof(*new_raw);
    public->cmdMemObj = &buffer->command_memory;
    public->cmdlist_ptr = new_raw;
    public->cmdlist_end_ptr = new_raw + raw_capacity;
    public->max_cmds_in_page = raw_capacity;
    return V_SUCCESS;
}

int
VL_CreateDMAList(v_cmdbuffer *public, int count)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(public);
    v_dmalist_entry *entries;

    if (!buffer || count < 0 || count > V_MAX_DMALIST_SIZE)
        return V_PARAM_ERROR;
    if (buffer->count || buffer->pending)
        return V_CMDBUFFER_INUSE;
    if (!count)
        count = V_DEFAULT_DMALIST_SIZE;
    entries = calloc((unsigned) count + 1, sizeof(*entries));
    if (!entries)
        return V_ALLOC_ERROR;
    free(public->dmastart_ptr);
    buffer->dma_capacity = (unsigned) count;
    buffer->dma_memory.v_addr = (v_u32 *) entries;
    buffer->dma_memory.size_bytes = ((unsigned) count + 1) * sizeof(*entries);
    public->dmaMemObj = &buffer->dma_memory;
    public->dmastart_ptr = entries;
    public->dmalist_ptr = entries;
    public->dmalist_end_ptr = entries + count;
    public->dmaend_ptr = NULL;
    public->max_dmalist_entries = count;
    public->avail_dmalist_entries = count;
    return V_SUCCESS;
}

static void
append_dma_descriptor(struct openspeedy3d_cmdbuffer *buffer, v_u32 *address, unsigned words, unsigned port)
{
    v_cmdbuffer *public = &buffer->public;
    v_dmalist_entry *descriptor = &public->dmastart_ptr[buffer->dma_count++];

    descriptor->addr = address;
    descriptor->length = ((v_u32) words << 2) | port;
    public->dmalist_ptr = descriptor + 1;
    public->dmaend_ptr = public->dmalist_ptr;
    public->dmaend_ptr->addr = NULL;
    public->dmaend_ptr->length = 0x80000000ul;
    public->avail_dmalist_entries = buffer->dma_capacity - buffer->dma_count;
}

static v_u32 *
reserve_raw_words(v_cmdbuffer **list, v_u32 words, v_u32 descriptors, int header)
{
    struct openspeedy3d_cmdbuffer *buffer;
    struct render_command *command;
    v_u32 *start;

    if (!list || !*list || !words || words > RAW_WORD_LIMIT || descriptors > V_MAX_DMALIST_SIZE)
        return NULL;
    buffer = record_with_limits(*list, 1, (unsigned) words, (unsigned) descriptors, header);
    if (!buffer || !allocate_raw_words(buffer) || !allocate_dma_entries(buffer))
        return NULL;
    start = buffer->public.cmdlist_ptr;
    if (buffer->count && buffer->commands[buffer->count - 1].kind == COMMAND_RAW_FIFO) {
        command = &buffer->commands[buffer->count - 1];
        command->args.raw.count += (unsigned) words;
    } else {
        command = &buffer->commands[buffer->count++];
        command->kind = COMMAND_RAW_FIFO;
        command->surface = NULL;
        command->flags = 0;
        command->args.raw.first = buffer->raw_count;
        command->args.raw.count = (unsigned) words;
    }
    buffer->raw_count += (unsigned) words;
    buffer->public.cmdlist_ptr += words;
    buffer->completion = V_SUCCESS;
    *list = &buffer->public;
    return start;
}

v_u32 *
VL_AddToCmdAndDMAList(v_cmdbuffer **list, v_u32 words, v_u32 descriptors)
{
    v_u32 *start = reserve_raw_words(list, words, descriptors, 1);
    struct openspeedy3d_cmdbuffer *buffer;

    if (!start)
        return NULL;
    buffer = buffer_state(*list);
    if (buffer->public.curr_dmacmd_len)
        buffer->public.dmalist_ptr[-1].length += words << 2;
    else
        append_dma_descriptor(buffer, start, (unsigned) words, V_WORD_FIFO_PORT);
    buffer->public.curr_dmacmd_len += words;
    return start;
}

v_u32 *
VL_AddToCmdList(v_cmdbuffer *buffer, v_u32 words)
{
    return VL_AddToCmdAndDMAList(&buffer, words, 0);
}

void
VL_PrepareNextDMACmd(v_cmdbuffer *buffer)
{
    struct openspeedy3d_cmdbuffer *state = buffer_state(buffer);

    if (state && !state->pending) {
        buffer->curr_dmacmd_len = 0;
        if (state->dma_count) {
            buffer->dmaend_ptr = buffer->dmastart_ptr + state->dma_count;
            buffer->dmaend_ptr->addr = NULL;
            buffer->dmaend_ptr->length = 0x80000000ul;
        }
    }
}

int
VL_AddDMACmd(v_cmdbuffer *public, v_u32 port, v_memory *memory, v_u32 *address, v_u32 words)
{
    struct openspeedy3d_cmdbuffer *buffer;
    v_u32 *target;
    unsigned i;

    if (!public || port > 3 || (words && !address))
        return V_PARAM_ERROR;
    if (!words)
        return V_SUCCESS;
    if (memory && (!find_memory(public->verite, memory) || !VL_GetDMAEntries(memory, address, words)))
        return V_PARAM_ERROR;
    target = reserve_raw_words(&public, words, 1, 0);
    if (!target)
        return record_error(public);
    buffer = buffer_state(public);
    for (i = 0; i < words; ++i)
        target[i] = openspeedy_fifo_swap(address[i], (unsigned) port);
    append_dma_descriptor(buffer, target, (unsigned) words, V_WORD_FIFO_PORT);
    public->curr_dmacmd_len = 0;
    return V_SUCCESS;
}

void
VL_ResetCmdBuffer(v_cmdbuffer *cmdbuffer)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);
    size_t i;

    if (cmdbuffer == NULL || buffer->pending)
        return;
    for (i = 0; i < buffer->count; ++i) {
        struct render_command *command = &buffer->commands[i];
        v_surface *surface = command->surface;
        if (!(command->flags & COMMAND_BORROWED)) {
            if (command->kind == COMMAND_UPLOAD)
                free(command->args.upload.pixels);
            else if (command->kind == COMMAND_SET_PALETTE)
                free(command->args.palette.colors);
            else if (command->kind == COMMAND_WARP)
                free((void *) command->args.warp.coordinates);
            else if (command->kind == COMMAND_COMPOSITE)
                free((void *) command->args.composite.rectangle.coordinates);
            else if (command->kind == COMMAND_PARTICLES || command->kind == COMMAND_QSPANS)
                free(command->args.stream.data);
            else if (command->kind == COMMAND_SPRITE)
                free(command->args.sprite.stream);
            else if (command->kind == COMMAND_FIFO_INDEX_WRITE)
                free(command->args.index.words);
            if (surface != NULL)
                --surface_state(surface)->references;
        }
    }
    buffer->count = 0;
    buffer->raw_count = buffer->dma_count = 0;
    cmdbuffer->cmdlist_ptr = buffer->command_memory.v_addr;
    cmdbuffer->dmalist_ptr = cmdbuffer->dmastart_ptr;
    cmdbuffer->dmaend_ptr = NULL;
    cmdbuffer->avail_dmalist_entries = cmdbuffer->max_dmalist_entries;
    cmdbuffer->curr_dmacmd_len = 0;
    buffer->completion = V_SUCCESS;
}

int
VL_DestroyCmdBuffer(v_cmdbuffer *cmdbuffer)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);
    v_cmdbuffer **link;

    if (cmdbuffer == NULL)
        return V_PARAM_ERROR;
    if (buffer->pending || buffer->in_callback)
        return V_CMDBUFFER_INUSE;

    VL_ResetCmdBuffer(cmdbuffer);
    link = &buffer->owner->buffers;
    while (*link != cmdbuffer)
        link = &buffer_state(*link)->next;
    *link = buffer->next;
    free(buffer->commands);
    free(buffer->command_memory.v_addr);
    free(buffer->public.dmastart_ptr);
    free(buffer);
    return V_SUCCESS;
}

void
VL_SetCmdBufferCallBack(v_cmdbuffer *cmdbuffer, void *callback)
{
    if (cmdbuffer && !buffer_state(cmdbuffer)->pending)
        cmdbuffer->pfnCallBack = (v_cmdbuffer *(*)(v_verite *, v_cmdbuffer *)) callback;
}

void *
VL_GetCmdBufferCallBack(v_cmdbuffer *cmdbuffer)
{
    return cmdbuffer ? (void *) cmdbuffer->pfnCallBack : NULL;
}

static int
indexed_four(unsigned format)
{
    return format >= V_PIXFMT_4I_565 && format <= V_PIXFMT_4I_1555;
}

static unsigned
surface_pixel_bytes(unsigned format)
{
    return format == V_PIXFMT_8I || indexed_four(format) ? 1u : ov_color_bytes(format);
}

static unsigned
surface_row_bytes(unsigned format, unsigned width)
{
    return indexed_four(format) ? (width + 1) / 2 : width * surface_pixel_bytes(format);
}

int
VL_LoadTexturePalette(v_surface *surface, int start, int count, v_u16 *entries)
{
    struct openspeedy3d_surface *state = surface_state(surface);

    if (!state || !indexed_four(state->format) || !entries || start < 0 || count < 0
        || start > 16 || count > 16 - start)
        return V_PARAM_ERROR;
    memcpy(state->palette + start, entries, count * sizeof(*entries));
    return V_SUCCESS;
}

int
VL_Load4BitTexturePalette(v_cmdbuffer *buffer, v_u16 *entries)
{
    struct render_command *command;

    if (!buffer || !entries)
        return V_PARAM_ERROR;
    command = append_command(buffer, COMMAND_TEXTURE_PALETTE, NULL);
    if (!command)
        return record_error(buffer);
    memcpy(command->args.texture_palette, entries, sizeof(command->args.texture_palette));
    return V_SUCCESS;
}

v_surface *
VL_CreateSurface(v_verite *verite, v_u32 buffer_mask, v_u32 pixtype,
                 v_u32 width, v_u32 height)
{
    struct openspeedy3d_surface *surface;
    struct openspeedy3d_context *context;
    v_u32 address, total_bytes;
    size_t area, size, offset = 0;
    unsigned row_bytes = surface_row_bytes((unsigned) pixtype, (unsigned) width);
    unsigned colors = ((buffer_mask & V_SURFACE_FRONT_BUFFER) != 0)
                      + ((buffer_mask & V_SURFACE_BACK_BUFFER) != 0);
    unsigned depth = (buffer_mask & V_SURFACE_Z_BUFFER) != 0;

    if (!verite || !verite->software || (!colors && !depth)
        || (buffer_mask & ~(V_SURFACE_FRONT_BUFFER | V_SURFACE_BACK_BUFFER | V_SURFACE_Z_BUFFER
                            | V_SURFACE_BUFFER_SEQ))
        || !row_bytes || (indexed_four((unsigned) pixtype) && (depth || colors != 1
                                                             || !(buffer_mask & V_SURFACE_FRONT_BUFFER)))
        || !width || !height
        || width > OV_RASTER_PIXEL_LIMIT || height > OV_RASTER_PIXEL_LIMIT)
        return NULL;

    context = verite->software;
    area = (size_t) width * height;
    size = area * (colors + depth);
    total_bytes = height * (colors * row_bytes + 2 * depth * width);
    address = (context->next_board_address + 63) & ~63ul;
    if (total_bytes > 0x7ffffffful - address)
        return NULL;
    surface = calloc(1, sizeof(*surface));
    if (!surface)
        return NULL;
    surface->storage = calloc(size, sizeof(*surface->storage));
    if (!surface->storage) {
        free(surface);
        return NULL;
    }

    surface->width = (unsigned) width;
    surface->height = (unsigned) height;
    surface->mask = (unsigned) buffer_mask;
    surface->format = (unsigned) pixtype;
    surface->public.buffer_mask = buffer_mask;
    surface->public.color_pad = 1;
    surface->public.pixel_type = pixtype;
    surface->public.width = width;
    surface->public.height = height;
    surface->public.linebytes = colors ? row_bytes : 0;
    surface->public.z_linebytes = depth ? 2 * width : 0;
    surface->public.stride = V_Stride(verite, surface->public.linebytes);
    surface->public.z_stride = V_Stride(verite, surface->public.z_linebytes);
    if (buffer_mask & V_SURFACE_FRONT_BUFFER) {
        surface->pixels = surface->storage;
        surface->public.front_buf_addr = address;
        offset = area;
        address += height * row_bytes;
    }
    if (buffer_mask & V_SURFACE_BACK_BUFFER) {
        surface->back = surface->storage + offset;
        surface->public.back_buf_addr = address;
        offset += area;
        address += height * row_bytes;
    }
    if (depth) {
        surface->depth = surface->storage + offset;
        surface->public.z_buf_addr = address;
        address += 2 * area;
    }
    if (indexed_four(surface->format))
        surface->public.palette = surface->palette;
    context->next_board_address = address;
    surface->owner = context;
    surface->descriptor = &surface->public;
    surface->next = context->surfaces;
    context->surfaces = surface->descriptor;
    surface->registry_next = surfaces;
    surfaces = surface;
    return surface->descriptor;
}

int
VL_DestroySurface(v_verite *verite, v_surface *surface)
{
    struct openspeedy3d_surface *state = surface_state(surface);
    v_surface **link;
    struct openspeedy3d_surface **registration;

    if (!verite || !state || verite->software != state->owner)
        return V_PARAM_ERROR;
    if (state->references != 0 || state->owner->active_callbacks)
        return V_CMDBUFFER_INUSE;
    if (state->owner->pending_head && (state->owner->destination == surface || state->owner->texture == surface
                                      || state->owner->depth == surface))
        return V_CMDBUFFER_INUSE;
    if (state->owner->destination == surface)
        state->owner->destination = NULL;
    if (state->owner->texture == surface)
        state->owner->texture = NULL;
    if (state->owner->depth == surface)
        state->owner->depth = NULL;
    if (state->owner->display == surface)
        state->owner->display = NULL;
    if (state->owner->display_odd == surface)
        state->owner->display_odd = NULL;

    link = &state->owner->surfaces;
    while (*link != surface)
        link = &surface_state(*link)->next;
    *link = state->next;
    registration = &surfaces;
    while (*registration != state)
        registration = &(*registration)->registry_next;
    *registration = state->registry_next;
    if (state->backing)
        --state->backing->references;
    free(state->storage);
    free(state);
    return V_SUCCESS;
}

static int
install_destination(v_cmdbuffer *buffer, v_surface *surface, unsigned mask)
{
    struct render_command *command;

    if (!buffer || !surface_state(surface) || buffer_state(buffer)->owner != surface_state(surface)->owner
        || !(surface_state(surface)->mask & mask) || !ov_color_format_valid(surface_state(surface)->format))
        return V_PARAM_ERROR;
    command = append_command(buffer, COMMAND_INSTALL_DESTINATION, surface);
    if (!command)
        return record_error(buffer);
    command->flags = mask;
    command->args.setting = !!surface->bgr;
    return V_SUCCESS;
}

int
VL_InstallDstBuffer(v_cmdbuffer *buffer, v_surface *surface)
{
    unsigned mask = surface && (surface->buffer_mask & V_SURFACE_BACK_BUFFER)
                    ? V_SURFACE_BACK_BUFFER : V_SURFACE_FRONT_BUFFER;
    return install_destination(buffer, surface, mask);
}

static v_u16 *surface_plane(struct openspeedy3d_surface *surface, v_u32 mask);

static int
upload_region(v_cmdbuffer *buffer, v_surface *surface, v_u16 *plane, unsigned x, unsigned y,
              unsigned pitch, unsigned width, unsigned height, const void *data, unsigned pixel_bytes)
{
    struct render_command *command;
    v_u16 *copy;
    unsigned y1, x1;
    unsigned packed_width = pixel_bytes ? width : (width + 1) / 2;

    if (!data || !ov_upload_span(packed_width, height, pitch, pixel_bytes ? pixel_bytes : 1))
        return V_PARAM_ERROR;
    if (buffer_state(buffer)->pending)
        return V_CMDBUFFER_INUSE;
    copy = malloc(width * height * sizeof(*copy));
    if (!copy)
        return V_ALLOC_ERROR;
    if (pixel_bytes) {
        ov_copy_texture(copy, width, data, pitch, width, height, pixel_bytes);
    } else {
        for (y1 = 0; y1 < height; ++y1) {
            const unsigned char *row = (const unsigned char *) data + y1 * pitch;
            for (x1 = 0; x1 < width; ++x1)
                copy[y1 * width + x1] = (row[x1 / 2] >> ((1u - (x1 & 1u)) * 4)) & 15u;
        }
    }
    command = append_command(buffer, COMMAND_UPLOAD, surface);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    command->args.upload.x = x;
    command->args.upload.y = y;
    command->args.upload.width = width;
    command->args.upload.height = height;
    command->args.upload.pixels = copy;
    command->args.upload.target = plane;
    return V_SUCCESS;
}

int
VL_FIFO_LoadSurface(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask,
                    v_u32 pitch, v_u32 width, v_u32 height, v_u32 *data)
{
    struct openspeedy3d_surface *state = surface_state(surface);
    v_u16 *plane;

    if (!buffer || !state || buffer_state(buffer)->owner != state->owner
        || width > state->width || height > state->height)
        return V_PARAM_ERROR;
    plane = surface_plane(state, mask);
    if (!plane)
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    return upload_region(buffer, surface, plane, 0, 0, (unsigned) pitch, (unsigned) width, (unsigned) height,
                         data, mask == V_SURFACE_Z_BUFFER ? 2
                               : indexed_four(state->format) ? 0 : surface_pixel_bytes(state->format));
}

int
VL_SetSurfaceClamp(v_surface *surface, v_u32 uclamp, v_u32 vclamp)
{
    if (!surface)
        return V_PARAM_ERROR;
    surface->clamp = (uclamp ? OV_CLAMP_U : 0) | (vclamp ? OV_CLAMP_V : 0);
    return V_SUCCESS;
}

int
VL_SetSurfaceChromaKey(v_surface *surface, v_u32 value)
{
    if (!surface)
        return V_PARAM_ERROR;
    surface->chromakey = value != 0;
    return V_SUCCESS;
}

int
VL_SetSurfaceChromaColor(v_surface *surface, v_u32 value)
{
    if (!surface)
        return V_PARAM_ERROR;
    surface->chroma_color = value & 0xffffu;
    return V_SUCCESS;
}

int
VL_SetSurfaceChromaMask(v_surface *surface, v_u32 value)
{
    if (!surface)
        return V_PARAM_ERROR;
    surface->chroma_mask = value & 0xffffu;
    return V_SUCCESS;
}

static int
install_texture(v_cmdbuffer *buffer, v_surface *surface, unsigned mask, int basic)
{
    struct openspeedy3d_surface *texture = surface_state(surface);
    struct render_command *command;

    if (!buffer || !texture || buffer_state(buffer)->owner != texture->owner
        || !(texture->mask & mask) || mask == V_SURFACE_Z_BUFFER
        || !ov_texture_size_valid(texture->width, texture->height))
        return V_PARAM_ERROR;
    command = append_command(buffer, COMMAND_INSTALL_TEXTURE, surface);
    if (!command)
        return record_error(buffer);
    command->flags = mask | (basic ? 0x100u : 0u);
    command->args.texture.binding.clamp = surface->clamp & (OV_CLAMP_U | OV_CLAMP_V);
    command->args.texture.binding.chromakey = (unsigned) surface->chromakey;
    command->args.texture.binding.chroma_color = (unsigned) surface->chroma_color & 0xffffu;
    command->args.texture.binding.chroma_mask = (unsigned) surface->chroma_mask & 0xffffu;
    command->args.texture.bgr = !!surface->bgr;
    command->args.texture.no_pad = !surface->color_pad;
    if (indexed_four(texture->format)) {
        command->flags |= 0x200;
        memcpy(command->args.texture.palette, texture->palette, sizeof(command->args.texture.palette));
    }
    return V_SUCCESS;
}

int
VL_InstallTextureMap(v_cmdbuffer *buffer, v_surface *surface)
{
    return install_texture(buffer, surface, V_SURFACE_FRONT_BUFFER, 0);
}

int
VL_InstallTextureMapBasic(v_cmdbuffer *buffer, v_surface *surface)
{
    return install_texture(buffer, surface, V_SURFACE_FRONT_BUFFER, 1);
}

int
VL_InstallZBuffer(v_cmdbuffer *cmdbuffer, v_surface *zbuffer_surf)
{
    struct openspeedy3d_surface *depth = surface_state(zbuffer_surf);

    if (!cmdbuffer || !depth || buffer_state(cmdbuffer)->owner != depth->owner || !depth->depth)
        return V_PARAM_ERROR;
    return append_command(cmdbuffer, COMMAND_INSTALL_DEPTH, zbuffer_surf)
           ? V_SUCCESS : record_error(cmdbuffer);
}

static v_u16 *
surface_plane(struct openspeedy3d_surface *surface, v_u32 mask)
{
    if (mask == V_SURFACE_FRONT_BUFFER && (surface->mask & mask))
        return surface->pixels;
    if (mask == V_SURFACE_BACK_BUFFER)
        return surface->back;
    if (mask == V_SURFACE_Z_BUFFER)
        return surface->depth;
    return NULL;
}

static v_u32
plane_address(v_surface *surface, unsigned mask)
{
    if (mask == V_SURFACE_FRONT_BUFFER)
        return surface->front_buf_addr;
    if (mask == V_SURFACE_BACK_BUFFER)
        return surface->back_buf_addr;
    return surface->z_buf_addr;
}

struct board_region {
    v_surface *surface;
    v_u16 *plane;
    unsigned mask, x, y;
};

static int
find_board_region(v_verite *verite, v_u32 address, struct board_region *match)
{
    v_surface *surface;

    if (!verite || !verite->software || !address)
        return 0;
    for (surface = verite->software->surfaces; surface; surface = surface_state(surface)->next) {
        struct openspeedy3d_surface *state = surface_state(surface);
        unsigned mask;
        if (state->backing)
            continue;
        for (mask = V_SURFACE_FRONT_BUFFER; mask <= V_SURFACE_Z_BUFFER; mask <<= 1) {
            v_u32 base = plane_address(surface, mask);
            unsigned pixel_bytes = mask == V_SURFACE_Z_BUFFER ? 2 : surface_pixel_bytes(state->format);
            unsigned pitch = mask == V_SURFACE_Z_BUFFER ? (unsigned) surface->z_linebytes
                                                       : (unsigned) surface->linebytes;
            v_u32 offset = address - base;
            if (base && offset < pitch * state->height && !(offset % pixel_bytes)) {
                match->surface = surface;
                match->plane = surface_plane(state, mask);
                match->mask = mask;
                match->x = (unsigned) ((offset % pitch) / pixel_bytes);
                if (indexed_four(state->format))
                    match->x *= 2;
                match->y = (unsigned) (offset / pitch);
                return 1;
            }
        }
    }
    return 0;
}

v_surface *
openspeedy_resolve_surface(v_verite *verite, v_u32 address, v_u32 *mask)
{
    struct board_region region;
    if (!find_board_region(verite, address, &region) || region.x || region.y)
        return NULL;
    if (mask)
        *mask = region.mask;
    return region.surface;
}

void
VL_PointSurface(v_verite *verite, v_u32 mask, v_u32 format, v_u32 width, v_u32 height,
                v_surface *description, v_foreignAddress address)
{
    struct board_region region;
    struct openspeedy3d_surface *source, *alias;
    unsigned src_mask;

    if (!description || surface_state(description))
        return;
    memset(description, 0, sizeof(*description));
    if (!find_board_region(verite, address, &region) || region.x || region.y
        || (mask != V_SURFACE_FRONT_BUFFER && mask != V_SURFACE_Z_BUFFER))
        return;
    source = surface_state(region.surface);
    src_mask = region.mask;
    if (width != source->width || height > source->height || !height
        || !ov_color_format_valid((unsigned) format)
        || (mask == V_SURFACE_Z_BUFFER) != (src_mask == V_SURFACE_Z_BUFFER)
        || (mask == V_SURFACE_FRONT_BUFFER && ov_color_bytes((unsigned) format) != ov_color_bytes(source->format)))
        return;
    alias = calloc(1, sizeof(*alias));
    if (!alias)
        return;
    description->buffer_mask = mask;
    description->pixel_type = format;
    description->width = width;
    description->height = height;
    description->color_pad = 1;
    if (mask == V_SURFACE_Z_BUFFER) {
        alias->depth = region.plane;
        description->z_buf_addr = address;
        description->z_linebytes = source->public.z_linebytes;
        description->z_stride = source->public.z_stride;
    } else {
        alias->pixels = region.plane;
        description->front_buf_addr = address;
        description->linebytes = source->public.linebytes;
        description->stride = source->public.stride;
    }
    alias->public = *description;
    alias->mask = (unsigned) mask;
    alias->format = (unsigned) format;
    alias->width = (unsigned) width;
    alias->height = (unsigned) height;
    alias->descriptor = description;
    alias->owner = source->owner;
    alias->backing = source;
    ++source->references;
    alias->next = alias->owner->surfaces;
    alias->owner->surfaces = description;
    alias->registry_next = surfaces;
    surfaces = alias;
}

int
openspeedy_resolve_memory_format(v_verite *verite, v_u32 address, v_u32 *format, v_u32 *pitch, v_u32 *x)
{
    struct board_region region;
    if (!find_board_region(verite, address, &region))
        return 0;
    *format = region.mask == V_SURFACE_Z_BUFFER ? V_PIXFMT_565 : region.surface->pixel_type;
    *pitch = region.mask == V_SURFACE_Z_BUFFER ? region.surface->z_linebytes : region.surface->linebytes;
    *x = region.x;
    return 1;
}

static int
record_indexed_fifo(v_cmdbuffer *buffer, const struct board_region *region, v_u32 pitch,
                    v_u32 row_bytes, v_u32 rows, const v_u32 *words, int fill)
{
    struct openspeedy3d_surface *state = surface_state(region->surface);
    unsigned plane_pitch = (state->width + 1) / 2;
    unsigned start = region->y * plane_pitch + region->x / 2;
    unsigned available = plane_pitch * state->height - start;
    unsigned row_words, i;
    v_u32 *copy = NULL;
    struct render_command *command;

    if (!row_bytes || !rows || row_bytes > available ||
        (rows > 1 && pitch > (available - row_bytes) / (rows - 1)))
        return V_PARAM_ERROR;
    row_words = (unsigned)(row_bytes + 3) / 4;
    if (!fill && row_words > RAW_WORD_LIMIT / rows)
        return V_CMDLIST_OVERFLOW;
    if (words && !fill) {
        unsigned count = row_words * (unsigned)rows;
        copy = malloc(count * sizeof(*copy));
        if (!copy)
            return V_ALLOC_ERROR;
        for (i = 0; i < count; ++i)
            copy[i] = openspeedy_fifo_swap(words[i], V_BYTE_FIFO_PORT);
    }
    command = append_command(buffer, words ? COMMAND_FIFO_INDEX_WRITE : COMMAND_FIFO_INDEX_READ, region->surface);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    command->args.index.plane = region->plane;
    command->args.index.words = copy;
    command->args.index.pattern = fill ? openspeedy_fifo_swap(words[0], V_BYTE_FIFO_PORT) : 0;
    command->args.index.start = start;
    command->args.index.pitch = (unsigned)pitch;
    command->args.index.rows = (unsigned)rows;
    command->args.index.row_bytes = (unsigned)row_bytes;
    command->args.index.width = state->width;
    command->args.index.plane_pitch = plane_pitch;
    return V_SUCCESS;
}

int
openspeedy_queue_fifo_indexed_write(v_cmdbuffer *buffer, v_u32 address, v_u32 pitch,
                                   v_u32 row_bytes, v_u32 rows, const v_u32 *words, int fill)
{
    struct board_region region;

    if (!buffer || !words || !find_board_region(buffer->verite, address, &region) ||
        region.mask == V_SURFACE_Z_BUFFER || !indexed_four((unsigned)region.surface->pixel_type))
        return V_PARAM_ERROR;
    return record_indexed_fifo(buffer, &region, pitch, row_bytes, rows, words, fill);
}

int
openspeedy_queue_fifo_memory_read(v_cmdbuffer *buffer, v_u32 address, v_u32 pitch,
                                  v_u32 row_bytes, v_u32 rows, int linear)
{
    struct board_region region;
    struct render_command *command;
    struct openspeedy3d_surface *state;
    unsigned pixel_bytes, start;

    if (!buffer || !row_bytes || !rows || !find_board_region(buffer->verite, address, &region))
        return V_PARAM_ERROR;
    state = surface_state(region.surface);
    if (region.mask != V_SURFACE_Z_BUFFER && indexed_four(state->format))
        return record_indexed_fifo(buffer, &region, pitch, row_bytes, linear ? 1 : rows, NULL, 0);
    pixel_bytes = region.mask == V_SURFACE_Z_BUFFER ? 2 : surface_pixel_bytes(state->format);
    start = region.y * state->width + region.x;
    if (row_bytes % pixel_bytes)
        return V_PARAM_ERROR;
    if (linear) {
        if (row_bytes / pixel_bytes > state->width * state->height - start)
            return V_PARAM_ERROR;
        rows = 1;
    } else if (row_bytes / pixel_bytes > state->width - region.x
               || rows > state->height - region.y || pitch != state->width * pixel_bytes) {
        return V_PARAM_ERROR;
    }
    command = append_command(buffer, COMMAND_FIFO_READ, region.surface);
    if (!command)
        return record_error(buffer);
    command->args.read.plane = region.plane;
    command->args.read.start = start;
    command->args.read.rows = (unsigned) rows;
    command->args.read.row_bytes = (unsigned) row_bytes;
    command->args.read.width = state->width;
    command->args.read.pixel_bytes = pixel_bytes;
    return V_SUCCESS;
}

static int
execute_fifo_read(v_verite *verite, const struct render_command *command)
{
    unsigned bytes = command->args.read.pixel_bytes;
    unsigned port = bytes == 1 ? V_BYTE_FIFO_PORT : V_SHORT_FIFO_PORT;
    unsigned y, x, i;
    int result;

    for (y = 0; y < command->args.read.rows; ++y) {
        const v_u16 *row = command->args.read.plane + command->args.read.start + y * command->args.read.width;
        for (x = 0; x < command->args.read.row_bytes; x += 4) {
            v_u32 word = 0;
            unsigned end = command->args.read.row_bytes - x;
            if (end > 4)
                end = 4;
            for (i = 0; i < end; i += bytes)
                word |= (v_u32) row[(x + i) / bytes] << (8 * i);
            result = openspeedy_fifo_reply(verite, openspeedy_fifo_swap(word, port));
            if (result != V_SUCCESS)
                return result;
        }
    }
    return V_SUCCESS;
}

static int
execute_fifo_indexed(v_verite *verite, const struct render_command *command)
{
    const struct fifo_index_transfer *transfer = &command->args.index;
    const unsigned source_words = (transfer->row_bytes + 3) / 4;
    const int writing = command->kind == COMMAND_FIFO_INDEX_WRITE;
    unsigned x, y;

    for (y = 0; y < transfer->rows; ++y) {
        unsigned offset = transfer->start + y * transfer->pitch;
        unsigned end = transfer->row_bytes;
        v_u32 output = 0;

        /* Later rows replace any overlapping part of a repeated fill. */
        if (writing && !transfer->words && y + 1 < transfer->rows && transfer->pitch < end)
            end = transfer->pitch;
        for (x = 0; x < end; ++x, ++offset) {
            unsigned x_index = 2 * (offset % transfer->plane_pitch);
            v_u16 *indices = transfer->plane + offset / transfer->plane_pitch * transfer->width + x_index;
            unsigned shift = 8 * (x & 3u);
            int pair = x_index + 1 < transfer->width;

            if (writing) {
                v_u32 pattern = transfer->words ? transfer->words[y * source_words + x / 4] : transfer->pattern;
                unsigned byte = (unsigned)(pattern >> shift) & 255u;
                indices[0] = (v_u16)(byte >> 4);
                if (pair)
                    indices[1] = (v_u16)(byte & 15u);
            } else {
                unsigned byte = (indices[0] & 15u) << 4;
                if (pair)
                    byte |= indices[1] & 15u;
                output |= (v_u32)byte << (24 - shift);
                if ((x & 3u) == 3 || x + 1 == end) {
                    int result = openspeedy_fifo_reply(verite, output);
                    if (result != V_SUCCESS)
                        return result;
                    output = 0;
                }
            }
        }
    }
    return V_SUCCESS;
}

int
VL_FIFO_MemWriteSprite(v_cmdbuffer *buffer, v_u32 address, v_u32 format, v_u32 bytes, v_u32 *stream)
{
    struct board_region region;
    struct render_command *command;
    unsigned offset, capacity, pixel_bytes, plane_bytes;
    void *copy;

    if (!buffer || !find_board_region(buffer->verite, address, &region) || indexed_four((unsigned) format))
        return V_PARAM_ERROR;
    pixel_bytes = surface_pixel_bytes((unsigned) format);
    plane_bytes = region.mask == V_SURFACE_Z_BUFFER ? 2 : surface_pixel_bytes((unsigned) region.surface->pixel_type);
    if (!pixel_bytes || pixel_bytes != plane_bytes || indexed_four((unsigned) region.surface->pixel_type))
        return V_PARAM_ERROR;
    offset = ((unsigned) region.surface->width * region.y + region.x) * pixel_bytes;
    capacity = (unsigned) (region.surface->width * region.surface->height) * pixel_bytes - offset;
    if (!ov_sprite_walk(stream, (unsigned) bytes, (unsigned) address, capacity, NULL, NULL))
        return V_PARAM_ERROR;
    copy = malloc(bytes);
    if (!copy)
        return V_ALLOC_ERROR;
    memcpy(copy, stream, bytes);
    command = append_command(buffer, COMMAND_SPRITE, region.surface);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    command->args.sprite.plane = region.plane;
    command->args.sprite.stream = copy;
    command->args.sprite.bytes = (unsigned) bytes;
    command->args.sprite.address = (unsigned) address;
    command->args.sprite.offset = offset;
    command->args.sprite.capacity = capacity;
    command->args.sprite.pixel_bytes = pixel_bytes;
    return V_SUCCESS;
}

int
VL_DMA_MemWriteSprite(v_cmdbuffer *buffer, v_u32 address, v_u32 format, v_u32 bytes, v_memory *stream)
{
    if (!buffer || !find_memory(buffer->verite, stream) || bytes > stream->size_bytes)
        return V_PARAM_ERROR;
    return VL_FIFO_MemWriteSprite(buffer, address, format, bytes, stream->v_addr);
}

static void
write_sprite_run(void *job, unsigned run_offset, const unsigned char *data, unsigned bytes)
{
    struct render_command *command = job;
    unsigned pixel_bytes = command->args.sprite.pixel_bytes;
    unsigned offset = command->args.sprite.offset + run_offset;
    v_u16 *plane = command->args.sprite.plane;
    unsigned i;

    for (i = 0; i < bytes; ++i) {
        unsigned position = offset + i;
        unsigned cell = position / pixel_bytes;
        unsigned shift = 8 * (position % pixel_bytes);
        plane[cell] = (v_u16) ((plane[cell] & ~(255u << shift)) | ((unsigned) data[i] << shift));
    }
}

static int
valid_transfer(const struct board_region *region, v_u32 format, v_u32 linebytes,
               v_u32 width, v_u32 height)
{
    struct openspeedy3d_surface *state = surface_state(region->surface);
    unsigned bytes = region->mask == V_SURFACE_Z_BUFFER ? 2 : surface_pixel_bytes(state->format);

    return !indexed_four(state->format) && !indexed_four((unsigned) format)
           && bytes == surface_pixel_bytes((unsigned) format)
           && width && height && width <= state->width - region->x && height <= state->height - region->y
           && (height == 1 || linebytes == bytes * state->width);
}

int
VL_FIFO_MemWriteRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 dest_pitch, v_u32 *data,
                    v_u32 format, v_u32 src_pitch, v_u32 width, v_u32 height)
{
    struct board_region region;

    if (!buffer)
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    if (!find_board_region(buffer->verite, address, &region)
        || !valid_transfer(&region, format, dest_pitch, width, height))
        return V_PARAM_ERROR;
    return upload_region(buffer, region.surface, region.plane, region.x, region.y,
                         (unsigned) src_pitch, (unsigned) width, (unsigned) height,
                         data, surface_pixel_bytes((unsigned) format));
}

int
VL_FIFO_MemWrite(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 *data, v_u32 format, v_u32 width)
{
    if (width > OV_RASTER_PIXEL_LIMIT)
        return V_PARAM_ERROR;
    return VL_FIFO_MemWriteRect(buffer, address, 0, data, format,
                               width * surface_pixel_bytes((unsigned) format), width, 1);
}

int
VL_DMA_MemWriteRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 dest_pitch, v_memory *data,
                   v_u32 format, v_u32 src_pitch, v_u32 width, v_u32 height)
{
    unsigned span;

    if (!buffer || !find_memory(buffer->verite, data))
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    span = ov_upload_span((unsigned) width, (unsigned) height, (unsigned) src_pitch, surface_pixel_bytes((unsigned) format));
    if (!span || span > data->size_bytes)
        return V_PARAM_ERROR;
    return VL_FIFO_MemWriteRect(buffer, address, dest_pitch, data->v_addr, format, src_pitch, width, height);
}

int
VL_DMA_MemWrite(v_cmdbuffer *buffer, v_foreignAddress address, v_memory *data, v_u32 format, v_u32 width)
{
    if (width > OV_RASTER_PIXEL_LIMIT)
        return V_PARAM_ERROR;
    return VL_DMA_MemWriteRect(buffer, address, 0, data, format,
                              width * surface_pixel_bytes((unsigned) format), width, 1);
}

int
VL_DMA_LoadSurface(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask,
                   v_u32 pitch, v_u32 width, v_u32 height, v_memory *data)
{
    unsigned bytes, span;

    if (!buffer || !surface || !find_memory(buffer->verite, data))
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    bytes = mask == V_SURFACE_Z_BUFFER ? 2 : surface_pixel_bytes((unsigned) surface->pixel_type);
    span = ov_upload_span(indexed_four((unsigned) surface->pixel_type) ? ((unsigned) width + 1) / 2 : (unsigned) width,
                          (unsigned) height, (unsigned) pitch, bytes);
    if (!span || span > data->size_bytes)
        return V_PARAM_ERROR;
    return VL_FIFO_LoadSurface(buffer, surface, mask, pitch, width, height, data->v_addr);
}

int
VL_MemFillRect(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pitch, v_u32 value,
               v_u32 format, v_u32 width, v_u32 height)
{
    struct board_region region;

    if (!buffer)
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    if (!find_board_region(buffer->verite, address, &region) || !valid_transfer(&region, format, pitch, width, height))
        return V_PARAM_ERROR;
    return VL_FillSurface(buffer, region.surface, region.mask, region.x, region.y, width, height, value);
}

int
VL_MemFill(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 value, v_u32 format, v_u32 width)
{
    return VL_MemFillRect(buffer, address, 0, value, format, width, 1);
}

int
VL_MemReadRect(v_verite *verite, v_u32 **data, v_u32 dest_pitch, v_foreignAddress address,
               v_u32 src_pitch, v_u32 format, v_u32 width, v_u32 height)
{
    struct board_region region;

    if (!find_board_region(verite, address, &region) || !valid_transfer(&region, format, src_pitch, width, height))
        return V_PARAM_ERROR;
    return VL_ReadSurface(verite, region.surface, region.mask, region.x, region.y, width, height, dest_pitch, data);
}

int
VL_MemRead(v_verite *verite, v_u32 **data, v_foreignAddress address, v_u32 format, v_u32 width)
{
    if (width > OV_RASTER_PIXEL_LIMIT)
        return V_PARAM_ERROR;
    return VL_MemReadRect(verite, data, width * surface_pixel_bytes((unsigned) format),
                          address, 0, format, width, 1);
}

static unsigned
clipped_extent(v_u32 size, unsigned available)
{
    return size < available ? (unsigned) size : available;
}

int
VL_CopySurface(v_cmdbuffer *cmdbuffer, v_surface *surface, v_u32 alu_mode, v_u32 buffer_mask,
               v_u16 dst_x, v_u16 dst_y, v_u16 width, v_u16 height, v_u16 src_x, v_u16 src_y)
{
    struct openspeedy3d_surface *state = surface_state(surface);
    struct render_command *command;
    v_u16 *plane;

    if (!cmdbuffer || !state || buffer_state(cmdbuffer)->owner != state->owner
        || alu_mode > V_ALUMODE_ONE)
        return V_PARAM_ERROR;
    plane = surface_plane(state, buffer_mask);
    if (!plane)
        return V_PARAM_ERROR;
    command = append_command(cmdbuffer, COMMAND_BLIT, surface);
    if (!command)
        return record_error(cmdbuffer);
    command->args.blit.operation.dst_x = dst_x;
    command->args.blit.operation.dst_y = dst_y;
    command->args.blit.operation.src_x = src_x;
    command->args.blit.operation.src_y = src_y;
    command->args.blit.operation.width = width;
    command->args.blit.operation.height = height;
    command->args.blit.operation.alu = (unsigned) alu_mode;
    command->args.blit.plane = plane;
    return V_SUCCESS;
}

int
VL_FillSurface(v_cmdbuffer *cmdbuffer, v_surface *surface, v_u32 buffer_mask,
               v_u32 xorg, v_u32 yorg, v_u32 width, v_u32 height, v_u32 data)
{
    struct openspeedy3d_surface *state = surface_state(surface);
    struct render_command *command;
    struct fill_region *fill;
    v_u16 *pixels;

    if (cmdbuffer == NULL || state == NULL || buffer_state(cmdbuffer)->owner != state->owner)
        return V_PARAM_ERROR;
    pixels = surface_plane(state, buffer_mask);
    if (!pixels)
        return V_PARAM_ERROR;
    if (width == 0 || height == 0 || xorg >= state->width || yorg >= state->height)
        return V_SUCCESS;

    command = append_command(cmdbuffer, COMMAND_FILL, surface);
    if (command == NULL)
        return record_error(cmdbuffer);
    fill = &command->args.fill;
    fill->x = (unsigned) xorg;
    fill->y = (unsigned) yorg;
    fill->width = clipped_extent(width, state->width - fill->x);
    fill->height = clipped_extent(height, state->height - fill->y);
    fill->pixel = (v_u16) data;
    fill->pixels = pixels;
    return V_SUCCESS;
}

int
VL_ReadSurface(v_verite *verite, v_surface *surface, v_u32 buffer_mask,
               v_u32 xorg, v_u32 yorg, v_u32 width, v_u32 height,
               v_u32 data_linebytes, v_u32 **data)
{
    struct openspeedy3d_surface *state = surface_state(surface);
    size_t row_bytes;
    unsigned y, pixel_bytes;
    const v_u16 *pixels;
    int result;

    if (verite == NULL || state == NULL || verite->software != state->owner
        || data == NULL || width == 0
        || height == 0 || xorg >= state->width || yorg >= state->height)
        return V_PARAM_ERROR;
    if (!surface_plane(state, buffer_mask))
        return V_PARAM_ERROR;

    width = clipped_extent(width, state->width - (unsigned) xorg);
    height = clipped_extent(height, state->height - (unsigned) yorg);
    pixel_bytes = buffer_mask == V_SURFACE_Z_BUFFER ? 2 : surface_pixel_bytes(state->format);
    row_bytes = buffer_mask == V_SURFACE_Z_BUFFER ? (size_t) width * 2
                                                 : surface_row_bytes(state->format, (unsigned) width);
    if (data_linebytes < row_bytes || data_linebytes > (size_t) -1 / height)
        return V_PARAM_ERROR;
    result = finish_submissions(verite->software);
    if (result != V_SUCCESS)
        return result;
    pixels = surface_plane(state, buffer_mask);

    if (*data == NULL) {
        *data = malloc((size_t) data_linebytes * height);
        if (*data == NULL)
            return V_ALLOC_ERROR;
    }

    for (y = 0; y < height; ++y) {
        const v_u16 *row = pixels + (yorg + y) * state->width + xorg;
        unsigned char *output = (unsigned char *) *data + y * data_linebytes;
        if (indexed_four(state->format)) {
            unsigned x;
            for (x = 0; x < width; x += 2)
                output[x / 2] = (unsigned char) (((row[x] & 15) << 4) | (x + 1 < width ? (row[x + 1] & 15) : 0));
        } else {
            ov_write_pixel_row(output, row, (unsigned) width, pixel_bytes);
        }
    }
    return V_SUCCESS;
}

int
VL_ContextInit(v_cmdbuffer *cmdbuffer)
{
    if (cmdbuffer == NULL)
        return V_PARAM_ERROR;
    return append_command(cmdbuffer, COMMAND_CONTEXT_INIT, NULL) != NULL
           ? V_SUCCESS : record_error(cmdbuffer);
}

int
VL_SetFGColorARGB(v_cmdbuffer *cmdbuffer, v_u32 fg_color)
{
    struct render_command *command;

    if (cmdbuffer == NULL)
        return V_PARAM_ERROR;
    command = append_command(cmdbuffer, COMMAND_FOREGROUND, NULL);
    if (command == NULL)
        return record_error(cmdbuffer);
    command->args.setting = (unsigned) fg_color;
    return V_SUCCESS;
}

int
VL_VertexSize(v_u32 v_type)
{
    return v_type <= 25 ? (int) ov_vertex_bytes((unsigned) v_type) : 0;
}

static int
queue_setting(v_cmdbuffer *cmdbuffer, enum command_kind kind, v_u32 value)
{
    struct render_command *command;

    if (!cmdbuffer)
        return V_PARAM_ERROR;
    command = append_command(cmdbuffer, kind, NULL);
    if (!command)
        return record_error(cmdbuffer);
    command->args.setting = (unsigned) value;
    return V_SUCCESS;
}

int
VL_SetSrcFunc(v_cmdbuffer *cmdbuffer, v_u32 src_func)
{
    if (src_func > V_SRCFUNC_MODULATE)
        return V_PARAM_ERROR;
    return queue_setting(cmdbuffer, COMMAND_SOURCE_FUNCTION, src_func);
}

int
VL_SetA(v_cmdbuffer *cmdbuffer, v_u32 a)
{
    return queue_setting(cmdbuffer, COMMAND_ALPHA, ov_alpha_fixed(ov_signed_word((unsigned) a)));
}

int
VL_SetBlendEnable(v_cmdbuffer *cmdbuffer, v_u32 blend_enable)
{
    if (blend_enable > V_BLEND_ENABLE)
        return V_PARAM_ERROR;
    return queue_setting(cmdbuffer, COMMAND_BLEND_ENABLE, blend_enable);
}

int
VL_SetBlendSrcFunc(v_cmdbuffer *cmdbuffer, v_u32 blend_src_func)
{
    if (blend_src_func > V_BLENDSRCALPHASATINV)
        return V_PARAM_ERROR;
    return queue_setting(cmdbuffer, COMMAND_BLEND_SRC, blend_src_func);
}

int
VL_SetBlendDstFunc(v_cmdbuffer *cmdbuffer, v_u32 blend_dst_func)
{
    if (blend_dst_func > V_BLEND1)
        return V_PARAM_ERROR;
    return queue_setting(cmdbuffer, COMMAND_BLEND_DST, blend_dst_func);
}

int
VL_SetZBufMode(v_cmdbuffer *cmdbuffer, v_u32 mode)
{
    if (mode > V_ZBUFMODE_GE)
        return V_PARAM_ERROR;
    return queue_setting(cmdbuffer, COMMAND_DEPTH_MODE, mode);
}

int
VL_SetZBufWrMode(v_cmdbuffer *cmdbuffer, v_u32 enable)
{
    if (enable > V_ZBUFWRMODE_ENABLE)
        return V_PARAM_ERROR;
    return queue_setting(cmdbuffer, COMMAND_DEPTH_WRITE, enable);
}

int
VL_SetZ(v_cmdbuffer *cmdbuffer, v_u32 z)
{
    return queue_setting(cmdbuffer, COMMAND_DEPTH_VALUE, z);
}

static int
queue_render_setting(v_cmdbuffer *cmdbuffer, enum ov_render_setting setting, v_u32 value)
{
    struct render_command *command;

    if (!cmdbuffer)
        return V_PARAM_ERROR;
    command = append_command(cmdbuffer, COMMAND_RENDER_SETTING, NULL);
    if (!command)
        return record_error(cmdbuffer);
    command->args.render.kind = setting;
    command->args.render.value = (unsigned) value;
    return V_SUCCESS;
}

int
VL_SetSrcFilter(v_cmdbuffer *cmdbuffer, v_u32 src_filter)
{
    if (src_filter > V_SRCFILTER_BILINEAR)
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_FILTER, src_filter);
}

int
VL_SetScissorX(v_cmdbuffer *cmdbuffer, v_u32 value)
{
    return queue_render_setting(cmdbuffer, OV_SCISSOR_X, value);
}

int
VL_SetScissorY(v_cmdbuffer *cmdbuffer, v_u32 value)
{
    return queue_render_setting(cmdbuffer, OV_SCISSOR_Y, value);
}

int
VL_SetChromaKey(v_cmdbuffer *cmdbuffer, v_u32 enable)
{
    if (enable > V_CHROMAKEY_ENABLE)
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_CHROMA_ENABLE, enable);
}

int
VL_SetChromaColor(v_cmdbuffer *cmdbuffer, v_u32 color, v_u32 format)
{
    if (!ov_color_format_valid((unsigned) format))
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_CHROMA_COLOR, color & 0xffffu);
}

int
VL_SetChromaMask(v_cmdbuffer *cmdbuffer, v_u32 mask, v_u32 format)
{
    if (!ov_color_format_valid((unsigned) format))
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_CHROMA_MASK, mask & 0xffffu);
}

int
VL_SetFogEnable(v_cmdbuffer *cmdbuffer, v_u32 enable)
{
    if (enable > V_FOG_ENABLE)
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_FOG_ENABLE, enable);
}

int
VL_SetFogColorRGB(v_cmdbuffer *cmdbuffer, v_u32 color)
{
    return queue_render_setting(cmdbuffer, OV_FOG_COLOR, color & 0xffffffu);
}

int
VL_SetFogColorBGR(v_cmdbuffer *cmdbuffer, v_u32 color)
{
    return queue_render_setting(cmdbuffer, OV_FOG_COLOR, ov_rgb_from_bgr((unsigned) color));
}

int
VL_SetF(v_cmdbuffer *cmdbuffer, v_u32 f)
{
    return queue_render_setting(cmdbuffer, OV_FOG_FACTOR, ov_alpha_fixed(ov_signed_word((unsigned) f)));
}

int
VL_SetDitherEnable(v_cmdbuffer *cmdbuffer, v_u32 enable)
{
    if (enable > V_DITHER_ENABLE)
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_DITHER_ENABLE, enable);
}

int
VL_SetDitherOffset(v_cmdbuffer *cmdbuffer, v_u32 offset)
{
    return queue_render_setting(cmdbuffer, OV_DITHER_OFFSET, offset & 0x33u);
}

int
VL_SetTranspReject(v_cmdbuffer *cmdbuffer, v_u32 enable)
{
    if (enable > 1)
        return V_PARAM_ERROR;
    return queue_render_setting(cmdbuffer, OV_ALPHA_REJECT, enable);
}

int
VL_SetAlphaThreshold(v_cmdbuffer *cmdbuffer, v_u8 threshold)
{
    return queue_render_setting(cmdbuffer, OV_ALPHA_THRESHOLD, threshold);
}

int
VL_SetSrcColorNoPad(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_SRC_NO_PAD, !!value);
}

int
VL_SetSwapUV(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_SWAP_UV, !!value);
}

int
VL_SetZScissorEnable(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_Z_SCISSOR, !!value);
}

int
VL_SetSrcBGR(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_SRC_BGR, !!value);
}

int
VL_SetUMask(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_U_MASK, value & 0x1fffu);
}

int
VL_SetVMask(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_V_MASK, value & 0x1fffu);
}

int
VL_SetUMultiplier(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_U_MULTIPLIER, value);
}

int
VL_SetVMultiplier(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_V_MULTIPLIER, value);
}

int
VL_SetSOffset(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_U_OFFSET, value);
}

int
VL_SetTOffset(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_V_OFFSET, value);
}

int
VL_SetALUMode(v_cmdbuffer *buffer, v_u32 value)
{
    if (value > V_ALUMODE_ONE)
        return V_PARAM_ERROR;
    return queue_render_setting(buffer, OV_ALU_MODE, value);
}

int
VL_SetYUV2RGB(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_YUV_TO_RGB, !!value);
}

int
VL_SetDstRdDisable(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_DST_READ_DISABLE, !!value);
}

int
VL_SetDstBGR(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_DST_BGR, !!value);
}

int
VL_SetPMask(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_PLANE_MASK, value);
}

int
VL_SetPat(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_PATTERN, value);
}

int
VL_SetPatLength(v_cmdbuffer *buffer, v_u32 value)
{
    if (value == 0 || value > 32)
        return V_PARAM_ERROR;
    return queue_render_setting(buffer, OV_PATTERN_LENGTH, value);
}

int
VL_SetPatEnable(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_PATTERN_ENABLE, !!value);
}

int
VL_SetPatOpaque(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_PATTERN_OPAQUE, !!value);
}

int
VL_SetPatOffset(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_PATTERN_OFFSET, value & 31u);
}

int
VL_SetBGColorARGB(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_BACKGROUND_COLOR, value);
}

int
VL_SetDstColorARGB(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_DST_COLOR, value);
}

int
VL_SetU(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_DRAW_U, value);
}

int
VL_SetV(v_cmdbuffer *buffer, v_u32 value)
{
    return queue_render_setting(buffer, OV_DRAW_V, value);
}

int
VL_SetBGColorABGR(v_cmdbuffer *buffer, v_u32 color)
{
    return VL_SetBGColorARGB(buffer, (color & 0xff000000ul) | ov_rgb_from_bgr((unsigned) color));
}

int
VL_SetDstColorABGR(v_cmdbuffer *buffer, v_u32 color)
{
    return VL_SetDstColorARGB(buffer, (color & 0xff000000ul) | ov_rgb_from_bgr((unsigned) color));
}

int
VL_SetUClamp(v_cmdbuffer *buffer, v_u32 enable)
{
    return queue_setting(buffer, COMMAND_CLAMP_AXIS, (OV_CLAMP_U << 8) | !!enable);
}

int
VL_SetVClamp(v_cmdbuffer *buffer, v_u32 enable)
{
    return queue_setting(buffer, COMMAND_CLAMP_AXIS, (OV_CLAMP_V << 8) | !!enable);
}

int
VL_SetDstFmt(v_cmdbuffer *buffer, v_u32 format)
{
    return ov_color_format_valid((unsigned) format)
           ? queue_setting(buffer, COMMAND_DESTINATION_FORMAT, format) : V_PARAM_ERROR;
}

int
VL_SetSrcFmt(v_cmdbuffer *buffer, v_u32 format)
{
    return !format || ov_color_format_valid((unsigned) format) || indexed_four((unsigned) format)
           ? queue_setting(buffer, COMMAND_TEXTURE_FORMAT, format) : V_PARAM_ERROR;
}

int
VL_SetDstBase(v_cmdbuffer *buffer, v_u32 address)
{
    v_u32 mask;
    v_surface *surface = buffer ? openspeedy_resolve_surface(buffer->verite, address, &mask) : NULL;

    if (!surface || mask == V_SURFACE_Z_BUFFER)
        return V_PARAM_ERROR;
    return install_destination(buffer, surface, mask);
}

int
VL_SetSrcBase(v_cmdbuffer *buffer, v_u32 address)
{
    v_u32 mask;
    v_surface *surface = buffer ? openspeedy_resolve_surface(buffer->verite, address, &mask) : NULL;

    if (!surface)
        return V_PARAM_ERROR;
    return install_texture(buffer, surface, mask, 1);
}

int
VL_SetZBase(v_cmdbuffer *buffer, v_u32 address)
{
    v_u32 mask;
    v_surface *surface = buffer ? openspeedy_resolve_surface(buffer->verite, address, &mask) : NULL;

    if (!surface || mask != V_SURFACE_Z_BUFFER)
        return V_PARAM_ERROR;
    return VL_InstallZBuffer(buffer, surface);
}

enum {
    STRIDE_SOURCE, STRIDE_DESTINATION, STRIDE_DEPTH
};

static int
queue_stride(v_cmdbuffer *buffer, unsigned plane, v_u32 stride)
{
    if (stride > 0x7f)
        return V_PARAM_ERROR;
    return queue_setting(buffer, COMMAND_SURFACE_STRIDE, (plane << 8) | stride);
}

int
VL_SetSrcStride(v_cmdbuffer *buffer, v_u32 stride)
{
    return queue_stride(buffer, STRIDE_SOURCE, stride);
}

int
VL_SetDstStride(v_cmdbuffer *buffer, v_u32 stride)
{
    return queue_stride(buffer, STRIDE_DESTINATION, stride);
}

int
VL_SetZStride(v_cmdbuffer *buffer, v_u32 stride)
{
    return queue_stride(buffer, STRIDE_DEPTH, stride);
}

int
VL_SetCurrentTexture(v_cmdbuffer *buffer, v_u32 base, v_u32 stride, v_u16 vmask, v_u16 umask,
                     v_u32 umult, v_u32 vmult)
{
    v_u32 mask;
    v_surface *surface = buffer ? openspeedy_resolve_surface(buffer->verite, base, &mask) : NULL;
    struct render_command *command;

    if (!surface || mask == V_SURFACE_Z_BUFFER || stride != surface->stride
        || !ov_texture_size_valid((unsigned) surface->width, (unsigned) surface->height))
        return V_PARAM_ERROR;
    command = append_command(buffer, COMMAND_CURRENT_TEXTURE, surface);
    if (!command)
        return record_error(buffer);
    command->flags = mask;
    command->args.coordinates.umask = umask;
    command->args.coordinates.vmask = vmask;
    command->args.coordinates.umult = (unsigned) umult;
    command->args.coordinates.vmult = (unsigned) vmult;
    return V_SUCCESS;
}

int
VL_SetSurfaceColorPad(v_surface *surface, v_u32 value)
{
    if (!surface)
        return V_PARAM_ERROR;
    surface->color_pad = !!value;
    return V_SUCCESS;
}

int
VL_SetSurfaceBGR(v_surface *surface, v_u32 value)
{
    if (!surface)
        return V_PARAM_ERROR;
    surface->bgr = !!value;
    return V_SUCCESS;
}

static int
queue_display(v_cmdbuffer *buffer, v_surface *surface, unsigned mask, enum command_kind kind, int refresh)
{
    struct render_command *command;

    if (!buffer || !surface_state(surface) || surface_state(surface)->owner != buffer_state(buffer)->owner
        || !surface_plane(surface_state(surface), mask) || mask == V_SURFACE_Z_BUFFER)
        return V_PARAM_ERROR;
    command = append_command(buffer, kind, surface);
    if (!command)
        return record_error(buffer);
    command->flags = mask | (refresh >= 0 ? 0x100u : 0u);
    command->args.setting = refresh >= 0 ? (unsigned) refresh : 0;
    return V_SUCCESS;
}

int
VL_DisplaySurface(v_cmdbuffer *buffer, v_surface *surface, v_u32 refresh_rate)
{
    if (refresh_rate > 255)
        return V_PARAM_ERROR;
    return queue_display(buffer, surface, V_SURFACE_FRONT_BUFFER, COMMAND_DISPLAY, (int) refresh_rate);
}

int
VL_SwapDisplaySurface(v_cmdbuffer *buffer, v_surface *surface)
{
    if (!surface || !(surface->buffer_mask & V_SURFACE_BACK_BUFFER))
        return buffer && surface ? V_SUCCESS : V_PARAM_ERROR;
    return queue_display(buffer, surface, V_SURFACE_FRONT_BUFFER, COMMAND_SWAP, -1);
}

int
VL_SetDisplayBase(v_cmdbuffer *buffer, v_foreignAddress address)
{
    v_u32 mask;
    v_surface *surface = buffer ? openspeedy_resolve_surface(buffer->verite, address, &mask) : NULL;

    if (!surface)
        return V_PARAM_ERROR;
    return queue_display(buffer, surface, (unsigned) mask, COMMAND_DISPLAY, -1);
}

int
VL_SetDisplay(v_cmdbuffer *buffer, v_foreignAddress address, v_u32 pitch, v_u32 format,
              v_u32 rate, v_u32 width, v_u32 height)
{
    v_u32 mask;
    v_surface *surface = buffer ? openspeedy_resolve_surface(buffer->verite, address, &mask) : NULL;

    if (!surface || pitch != surface->linebytes || format != surface->pixel_type
        || width != surface->width || height != surface->height || rate > 255)
        return V_PARAM_ERROR;
    return queue_display(buffer, surface, (unsigned) mask, COMMAND_DISPLAY, (int) rate);
}

int
VL_SetStereoDisplayBase(v_cmdbuffer *buffer, v_foreignAddress even_address, v_foreignAddress odd_address)
{
    v_u32 even_mask, odd_mask;
    v_surface *even, *odd;
    struct openspeedy3d_cmdbuffer *target;
    struct render_command *command;

    if (!buffer)
        return V_PARAM_ERROR;
    even = openspeedy_resolve_surface(buffer->verite, even_address, &even_mask);
    odd = openspeedy_resolve_surface(buffer->verite, odd_address, &odd_mask);
    if (!even || !odd || even_mask == V_SURFACE_Z_BUFFER || odd_mask == V_SURFACE_Z_BUFFER
        || even->pixel_type != odd->pixel_type || even->width != odd->width || even->height != odd->height)
        return V_PARAM_ERROR;
    target = record_destination(buffer, 2);
    if (!target)
        return record_error(buffer);
    command = &target->commands[target->count++];
    command->kind = COMMAND_STEREO_EVEN;
    command->surface = even;
    command->flags = (unsigned) even_mask;
    ++surface_state(even)->references;
    command = &target->commands[target->count++];
    command->kind = COMMAND_STEREO_ODD;
    command->surface = odd;
    command->flags = (unsigned) odd_mask;
    ++surface_state(odd)->references;
    target->completion = V_SUCCESS;
    return V_SUCCESS;
}

int
VL_SetPalette(v_cmdbuffer *buffer, v_u16 start, v_u16 count, v_u32 *colors)
{
    struct render_command *command;
    v_u32 *copy;

    if (!buffer || start > 256 || count > 256u - start || (count && !colors))
        return V_PARAM_ERROR;
    if (!count)
        return V_SUCCESS;
    copy = malloc(count * sizeof(*copy));
    if (!copy)
        return V_ALLOC_ERROR;
    memcpy(copy, colors, count * sizeof(*copy));
    command = append_command(buffer, COMMAND_SET_PALETTE, NULL);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    command->args.palette.start = start;
    command->args.palette.count = count;
    command->args.palette.colors = copy;
    return V_SUCCESS;
}

int
VL_WaitForDisplaySwitch(v_cmdbuffer *buffer)
{
    return queue_setting(buffer, COMMAND_WAIT_DISPLAY, 0);
}

static int
queue_triangles(v_cmdbuffer *cmdbuffer, v_u32 type, unsigned count, const void *verts, int fan)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);
    unsigned i;

    if (!buffer || !verts || !count || !VL_VertexSize(type))
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    if (count > buffer->capacity - buffer->count) {
        ov_triangle triangle;
        if (!cmdbuffer->pfnCallBack || count > buffer->capacity)
            return V_CMDLIST_OVERFLOW;
        for (i = 0; i < count; ++i)
            if (!ov_triangle_from_stream(&triangle, (unsigned) type, verts, i, fan))
                return V_PARAM_ERROR;
        buffer = record_destination(cmdbuffer, count);
        if (!buffer)
            return record_error(cmdbuffer);
    }

    /* Publish the batch only after every vertex has been validated. */
    for (i = 0; i < count; ++i) {
        struct render_command *command = &buffer->commands[buffer->count + i];
        if (!ov_triangle_from_stream(&command->args.triangle, (unsigned) type, verts, i, fan))
            return V_PARAM_ERROR;
        command->kind = COMMAND_TRIANGLE;
        command->surface = NULL;
        command->flags = 0;
    }
    buffer->count += count;
    buffer->completion = V_SUCCESS;
    return V_SUCCESS;
}

int
VL_Triangle(v_cmdbuffer *cmdbuffer, v_u32 v_type, v_u32 *verts)
{
    return queue_triangles(cmdbuffer, v_type, 1, verts, 0);
}

int
VL_Tristrip(v_cmdbuffer *cmdbuffer, v_u32 v_type, v_u32 tri_count, v_u32 *verts)
{
    return queue_triangles(cmdbuffer, v_type, (unsigned) tri_count, verts, 0);
}

int
VL_Trifan(v_cmdbuffer *cmdbuffer, v_u32 v_type, v_u32 vert_count, v_u32 *verts)
{
    if (vert_count < 3)
        return V_PARAM_ERROR;
    return queue_triangles(cmdbuffer, v_type, (unsigned) vert_count - 2, verts, 1);
}

int
VL_TriangleFill(v_cmdbuffer *cmdbuffer, v_u32 x0, v_u32 y0, v_u32 x1, v_u32 y1,
                v_u32 x2, v_u32 y2)
{
    struct render_command *command;
    ov_triangle triangle = { 0 };

    if (cmdbuffer == NULL)
        return V_PARAM_ERROR;

    triangle.points[0].x = ov_signed_word((unsigned) x0);
    triangle.points[0].y = ov_signed_word((unsigned) y0);
    triangle.points[1].x = ov_signed_word((unsigned) x1);
    triangle.points[1].y = ov_signed_word((unsigned) y1);
    triangle.points[2].x = ov_signed_word((unsigned) x2);
    triangle.points[2].y = ov_signed_word((unsigned) y2);
    if (!ov_triangle_valid(&triangle))
        return V_PARAM_ERROR;

    command = append_command(cmdbuffer, COMMAND_TRIANGLE, NULL);
    if (command == NULL)
        return record_error(cmdbuffer);
    command->args.triangle = triangle;
    return V_SUCCESS;
}

int
VL_QOffset(v_u32 v_type)
{
    return VL_VertexSize(v_type) ? ov_vertex_q_offset((unsigned) v_type) : -1;
}

void
VL_QNormalize(v_u32 *q0, v_u32 *q1, v_u32 *q2)
{
    unsigned a, b, c;

    if (!q0 || !q1 || !q2)
        return;
    a = (unsigned) *q0;
    b = (unsigned) *q1;
    c = (unsigned) *q2;
    ov_q_normalize(&a, &b, &c);
    *q0 = a;
    *q1 = b;
    *q2 = c;
}

int
VL_Triangle3(v_cmdbuffer *buffer, v_u32 type, v_u32 *a, v_u32 *b, v_u32 *c)
{
    ov_triangle triangle;
    struct render_command *command;
    int q_offset = VL_QOffset(type);

    if (!buffer || !VL_VertexSize(type) || !ov_triangle_from_vertices(&triangle, (unsigned) type, a, b, c))
        return V_PARAM_ERROR;
    if (q_offset >= 0)
        ov_q_normalize(&triangle.q[0], &triangle.q[1], &triangle.q[2]);
    command = append_command(buffer, COMMAND_TRIANGLE, NULL);
    if (!command)
        return record_error(buffer);
    command->args.triangle = triangle;
    return V_SUCCESS;
}

enum {
    SEGMENT_LAST_PIXEL = 1,
    SEGMENT_ANTIALIAS = 2,
    SEGMENT_INTEGER = 4,
    SEGMENT_DOT = 8,
    SEGMENT_EDGE = 16
};

static int
read_segment(ov_triangle *segment, v_u32 type, const void *verts, unsigned index,
             unsigned stride, unsigned flags)
{
    const unsigned char *a = (const unsigned char *) verts + index * stride;
    const unsigned char *b = (flags & SEGMENT_DOT) ? a : a + stride;

    if (flags & SEGMENT_INTEGER) {
        v_xy points[2];

        points[0].x = ov_signed_word(((unsigned) a[3] << 24) | ((unsigned) a[2] << 16));
        points[0].y = ov_signed_word(((unsigned) a[1] << 24) | ((unsigned) a[0] << 16));
        points[1].x = ov_signed_word(((unsigned) b[3] << 24) | ((unsigned) b[2] << 16));
        points[1].y = ov_signed_word(((unsigned) b[1] << 24) | ((unsigned) b[0] << 16));
        return ov_triangle_from_vertices(segment, V_FIFO_XY, points, points + 1, points + 1);
    }
    return ov_triangle_from_vertices(segment, (unsigned) type, a, b, b);
}

static int
queue_segments(v_cmdbuffer *buffer, v_u32 type, v_u32 count, const void *verts, unsigned flags)
{
    unsigned i, stride = (flags & SEGMENT_INTEGER) ? 4 : (unsigned) VL_VertexSize(type);
    struct openspeedy3d_cmdbuffer *record;
    ov_triangle segment;

    if (!buffer || !verts || !stride || !count || count >= (unsigned) INT_MAX / stride)
        return V_PARAM_ERROR;
    if (buffer_state(buffer)->pending)
        return V_CMDBUFFER_INUSE;
    if (count > buffer_state(buffer)->capacity)
        return V_CMDLIST_OVERFLOW;
    for (i = 0; i < count; ++i)
        if (!read_segment(&segment, type, verts, i, stride, flags))
            return V_PARAM_ERROR;
    record = record_destination(buffer, count);
    if (!record)
        return record_error(buffer);
    for (i = 0; i < count; ++i) {
        struct render_command *command = &record->commands[record->count + i];
        read_segment(&command->args.triangle, type, verts, i, stride, flags);
        command->kind = COMMAND_SEGMENT;
        command->surface = NULL;
        command->flags = flags & (SEGMENT_ANTIALIAS | SEGMENT_EDGE);
        if (i + 1 == count)
            command->flags |= flags & SEGMENT_LAST_PIXEL;
    }
    record->count += count;
    record->completion = V_SUCCESS;
    return V_SUCCESS;
}

int
VL_Dot(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertex)
{
    return queue_segments(buffer, type, 1, vertex, SEGMENT_LAST_PIXEL | SEGMENT_DOT);
}

int
VL_Line(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertices)
{
    return queue_segments(buffer, type, 1, vertices, SEGMENT_LAST_PIXEL);
}

int
VL_Polyline(v_cmdbuffer *buffer, v_u32 type, v_u32 segments, v_u32 *vertices)
{
    return queue_segments(buffer, type, segments, vertices, SEGMENT_LAST_PIXEL);
}

int
VL_IntLine(v_cmdbuffer *buffer, v_u32 last, v_u16 x0, v_u16 y0, v_u16 x1, v_u16 y1)
{
    v_u32 packed[2];

    packed[0] = ((v_u32) x0 << 16) | y0;
    packed[1] = ((v_u32) x1 << 16) | y1;
    return VL_IntPolyline(buffer, last, 1, packed);
}

int
VL_IntPolyline(v_cmdbuffer *buffer, v_u32 last, v_u32 segments, v_u32 *vertices)
{
    if (last > 1)
        return V_PARAM_ERROR;
    return queue_segments(buffer, V_FIFO_XY, segments, vertices, SEGMENT_INTEGER | (unsigned) last);
}

int
VL_AALine(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertices)
{
    return queue_segments(buffer, type, 1, vertices, SEGMENT_LAST_PIXEL | SEGMENT_ANTIALIAS);
}

int
VL_AAEdge(v_cmdbuffer *buffer, v_u32 type, v_u32 *a, v_u32 *b)
{
    v_u32 vertices[22];
    int bytes = VL_VertexSize(type);

    if (!bytes || !a || !b)
        return V_PARAM_ERROR;
    memcpy(vertices, a, bytes);
    memcpy((unsigned char *) vertices + bytes, b, bytes);
    return queue_segments(buffer, type, 1, vertices, SEGMENT_LAST_PIXEL | SEGMENT_EDGE);
}

static int
queue_rectangle(v_cmdbuffer *buffer, const ov_triangle triangles[2])
{
    struct openspeedy3d_cmdbuffer *record = record_destination(buffer, 2);
    unsigned i;

    if (!record)
        return record_error(buffer);
    for (i = 0; i < 2; ++i) {
        struct render_command *command = &record->commands[record->count++];
        command->kind = COMMAND_TRIANGLE;
        command->surface = NULL;
        command->flags = 0;
        command->args.triangle = triangles[i];
    }
    record->completion = V_SUCCESS;
    return V_SUCCESS;
}

int
VL_Rectangle(v_cmdbuffer *buffer, v_u32 type, v_u32 width, v_u32 height, v_u32 *vertex)
{
    ov_triangle triangles[2];

    if (!buffer || !VL_VertexSize(type)
        || !ov_rectangle_from_vertex(triangles, (unsigned) type, vertex, ov_signed_word((unsigned) width),
                                     ov_signed_word((unsigned) height)))
        return V_PARAM_ERROR;
    return queue_rectangle(buffer, triangles);
}

int
VL_Span(v_cmdbuffer *buffer, v_u32 type, v_u32 *vertices)
{
    ov_triangle triangles[2];
    unsigned bytes = (unsigned) VL_VertexSize(type);
    int status;

    if (!buffer || !vertices || !bytes)
        return V_PARAM_ERROR;
    status = ov_span_from_vertices(triangles, (unsigned) type, vertices,
                                   (const unsigned char *) vertices + bytes);
    if (status == 2)
        return V_SUCCESS;
    return status ? queue_rectangle(buffer, triangles) : V_PARAM_ERROR;
}

int
VL_Square(v_cmdbuffer *buffer, v_u32 type, v_u32 side, v_u32 *vertex)
{
    return VL_Rectangle(buffer, type, side, side, vertex);
}

int
VL_Affine(v_cmdbuffer *buffer, v_u32 x, v_u32 y, v_u32 u, v_u32 v,
          v_u32 width, v_u32 height, v_u32 dudx, v_u32 dvdx, v_u32 dudy, v_u32 dvdy)
{
    ov_triangle triangles[2];
    v_xyuv vertex;
    double right_u, right_v, bottom_u, bottom_v;
    unsigned i;
    ov_point corners[4];

    if (!buffer)
        return V_PARAM_ERROR;
    if (width > 2u * OV_RASTER_COORD_LIMIT || height > 2u * OV_RASTER_COORD_LIMIT
        || ov_signed_word((unsigned) x) < -OV_RASTER_COORD_LIMIT
        || ov_signed_word((unsigned) x) > OV_RASTER_COORD_LIMIT
        || ov_signed_word((unsigned) y) < -OV_RASTER_COORD_LIMIT
        || ov_signed_word((unsigned) y) > OV_RASTER_COORD_LIMIT)
        return V_PARAM_ERROR;
    vertex.x = ov_signed_word((unsigned) x) + (v_s32) (width / 2);
    vertex.y = ov_signed_word((unsigned) y) + (v_s32) (height / 2);
    vertex.u = ov_signed_word((unsigned) u);
    vertex.v = ov_signed_word((unsigned) v);
    if (!ov_rectangle_from_vertex(triangles, V_FIFO_XYUV, &vertex,
                                  ov_signed_word((unsigned) width), ov_signed_word((unsigned) height)))
        return V_PARAM_ERROR;
    right_u = ov_signed_word((unsigned) dudx) * ((double) width / 16777216.0);
    right_v = ov_signed_word((unsigned) dvdx) * ((double) width / 16777216.0);
    bottom_u = ov_signed_word((unsigned) dudy) * ((double) height / 16777216.0);
    bottom_v = ov_signed_word((unsigned) dvdy) * ((double) height / 16777216.0);
    for (i = 0; i < 4; ++i) {
        double s = vertex.u + (i & 1 ? right_u : 0) + (i & 2 ? bottom_u : 0);
        double t = vertex.v + (i & 1 ? right_v : 0) + (i & 2 ? bottom_v : 0);
        if (s < INT_MIN || s > INT_MAX || t < INT_MIN || t > INT_MAX)
            return V_PARAM_ERROR;
        corners[i].x = (int) s;
        corners[i].y = (int) t;
    }
    triangles[0].uv[0] = corners[0];
    triangles[1].uv[0] = corners[0];
    triangles[0].uv[1] = corners[1];
    triangles[0].uv[2] = corners[3];
    triangles[1].uv[1] = corners[3];
    triangles[1].uv[2] = corners[2];
    return queue_rectangle(buffer, triangles);
}

int
VL_FIFO_Warp(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
             v_u32 u, v_u32 v, v_u32 *coordinates)
{
    size_t bytes;
    v_u32 *copy;
    struct render_command *command;

    if (!buffer || (width && height && !coordinates) || width > OV_RASTER_PIXEL_LIMIT
        || height > OV_RASTER_PIXEL_LIMIT)
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    bytes = (size_t) width * height * 2 * sizeof(*coordinates);
    copy = malloc(bytes);
    if (!copy)
        return V_ALLOC_ERROR;
    memcpy(copy, coordinates, bytes);
    command = append_command(buffer, COMMAND_WARP, NULL);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    command->args.warp.x = x;
    command->args.warp.y = y;
    command->args.warp.width = width;
    command->args.warp.height = height;
    command->args.warp.u_offset = (unsigned) u;
    command->args.warp.v_offset = (unsigned) v;
    command->args.warp.coordinates = copy;
    return V_SUCCESS;
}

int
VL_DMA_Warp(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
            v_u32 u, v_u32 v, v_memory *coordinates)
{
    if (!buffer || !find_memory(buffer->verite, coordinates) || width > OV_RASTER_PIXEL_LIMIT
        || height > OV_RASTER_PIXEL_LIMIT || (v_u32) width * height * 8 > coordinates->size_bytes)
        return V_PARAM_ERROR;
    return VL_FIFO_Warp(buffer, x, y, width, height, u, v, coordinates->v_addr);
}

int
VL_FIFO_Composite_Rect(v_cmdbuffer *buffer, v_u16 format, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                       v_u32 u_start, v_u32 v_start, v_u32 u_stop, v_u32 v_stop, v_u32 *pixels)
{
    size_t bytes;
    void *copy;
    struct render_command *command;
    ov_composite *blit;

    if (!buffer || format != V_PIXFMT_8888 || width > OV_RASTER_PIXEL_LIMIT
        || height > OV_RASTER_PIXEL_LIMIT || (width && height && !pixels))
        return V_PARAM_ERROR;
    if (!width || !height)
        return V_SUCCESS;
    bytes = (size_t) width * height * sizeof(*pixels);
    copy = malloc(bytes);
    if (!copy)
        return V_ALLOC_ERROR;
    memcpy(copy, pixels, bytes);
    command = append_command(buffer, COMMAND_COMPOSITE, NULL);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    blit = &command->args.composite;
    blit->rectangle.x = x;
    blit->rectangle.y = y;
    blit->rectangle.width = width;
    blit->rectangle.height = height;
    blit->rectangle.u_offset = (unsigned) u_start;
    blit->rectangle.v_offset = (unsigned) v_start;
    blit->rectangle.coordinates = copy;
    blit->u_end = (unsigned) u_stop;
    blit->v_end = (unsigned) v_stop;
    return V_SUCCESS;
}

int
VL_DMA_Composite_Rect(v_cmdbuffer *buffer, v_u16 format, v_u16 x, v_u16 y, v_u16 width, v_u16 height,
                      v_u32 u_start, v_u32 v_start, v_u32 u_stop, v_u32 v_stop, v_memory *pixels)
{
    if (!buffer || !find_memory(buffer->verite, pixels) || width > OV_RASTER_PIXEL_LIMIT
        || height > OV_RASTER_PIXEL_LIMIT || (v_u32) width * height * 4 > pixels->size_bytes)
        return V_PARAM_ERROR;
    return VL_FIFO_Composite_Rect(buffer, format, x, y, width, height,
                                   u_start, v_start, u_stop, v_stop, pixels->v_addr);
}

static int
queue_pixel_stream(v_cmdbuffer *buffer, unsigned count, const v_u32 *data,
                   unsigned words, enum command_kind kind)
{
    void *copy;
    struct render_command *command;

    if (!buffer || (count && !data))
        return V_PARAM_ERROR;
    if (!count)
        return V_SUCCESS;
    copy = malloc(words * sizeof(*data));
    if (!copy)
        return V_ALLOC_ERROR;
    memcpy(copy, data, words * sizeof(*data));
    command = append_command(buffer, kind, NULL);
    if (!command) {
        free(copy);
        return record_error(buffer);
    }
    command->args.stream.data = copy;
    command->args.stream.count = count;
    return V_SUCCESS;
}

int
VL_FIFO_Particles(v_cmdbuffer *buffer, v_u32 count, v_u32 *particles)
{
    if (count > RAW_WORD_LIMIT / 4)
        return V_PARAM_ERROR;
    return queue_pixel_stream(buffer, (unsigned) count, particles, 4 * (unsigned) count, COMMAND_PARTICLES);
}

int
VL_DMA_Particles(v_cmdbuffer *buffer, v_u32 count, v_memory *particles)
{
    if (!buffer || !find_memory(buffer->verite, particles) || count > particles->size_bytes / 16ul)
        return V_PARAM_ERROR;
    return VL_FIFO_Particles(buffer, count, particles->v_addr);
}

int
VL_FIFO_QSpan(v_cmdbuffer *buffer, v_u32 count, v_u32 *spans)
{
    unsigned i;

    if (count > (RAW_WORD_LIMIT - 5) / 6 || (count && !spans))
        return V_PARAM_ERROR;
    if (count && spans[6 * count + 4] != 0x80000000ul)
        return V_PARAM_ERROR;
    for (i = 0; i < count; ++i)
        if (spans[6 * i + 4] == 0x80000000ul || spans[6 * i + 5] > 65535ul)
            return V_PARAM_ERROR;
    return queue_pixel_stream(buffer, (unsigned) count, spans, 6 * (unsigned) count + 4, COMMAND_QSPANS);
}

int
VL_DMA_QSpan(v_cmdbuffer *buffer, v_u32 count, v_memory *spans)
{
    if (!buffer || !find_memory(buffer->verite, spans)
        || (count && (spans->size_bytes < 20 || count > (spans->size_bytes - 20) / 24)))
        return V_PARAM_ERROR;
    return VL_FIFO_QSpan(buffer, count, spans->v_addr);
}

int
VL_Sync(v_cmdbuffer *buffer)
{
    return queue_setting(buffer, COMMAND_SYNC, 0);
}

int
VL_FrameMarker(v_cmdbuffer *buffer, int frame)
{
    return queue_setting(buffer, COMMAND_FRAME_MARKER, (unsigned) frame);
}

int
VL_TimerResetAll(v_cmdbuffer *buffer)
{
    return queue_setting(buffer, COMMAND_TIMER_RESET, 0);
}

int
VL_TimerStart(v_cmdbuffer *buffer, int timer)
{
    return (unsigned) timer < 32 ? queue_setting(buffer, COMMAND_TIMER_START, timer) : V_PARAM_ERROR;
}

int
VL_TimerStop(v_cmdbuffer *buffer, int timer)
{
    return (unsigned) timer < 32 ? queue_setting(buffer, COMMAND_TIMER_STOP, timer) : V_PARAM_ERROR;
}

int
openspeedy_queue_fifo_timer_read(v_cmdbuffer *buffer, unsigned timer)
{
    return timer < 32 ? queue_setting(buffer, COMMAND_TIMER_READ, timer) : V_PARAM_ERROR;
}

static void
stop_render_timer(struct render_timer *timer)
{
    if (timer->running) {
        timer->elapsed += clock() - timer->started;
        timer->running = 0;
    }
}

float
VL_TimerGet(v_cmdbuffer *buffer, int timer)
{
    struct render_timer *counter;

    if (!buffer || (unsigned) timer >= 32)
        return 0.0f;
    if (buffer_state(buffer)->pending) {
        if (finish_submissions(buffer_state(buffer)->owner) != V_SUCCESS)
            return 0.0f;
    } else if (VL_IssueCmdBuffer(buffer->verite, buffer) != V_SUCCESS) {
        return 0.0f;
    }
    counter = &buffer_state(buffer)->owner->timers[timer];
    stop_render_timer(counter);
    return (float) counter->elapsed / CLOCKS_PER_SEC;
}

int
VL_SetFGColorABGR(v_cmdbuffer *buffer, v_u32 color)
{
    return VL_SetFGColorARGB(buffer, (color & 0xff000000ul) | ov_rgb_from_bgr((unsigned) color));
}

static int
set_foreground_channel(v_cmdbuffer *buffer, unsigned shift, v_u32 value)
{
    return queue_setting(buffer, COMMAND_FOREGROUND_CHANNEL,
                         (shift << 8) | ov_alpha_fixed(ov_signed_word((unsigned) value)));
}

int
VL_SetR(v_cmdbuffer *buffer, v_u32 value)
{
    return set_foreground_channel(buffer, 16, value);
}

int
VL_SetG(v_cmdbuffer *buffer, v_u32 value)
{
    return set_foreground_channel(buffer, 8, value);
}

int
VL_SetB(v_cmdbuffer *buffer, v_u32 value)
{
    return set_foreground_channel(buffer, 0, value);
}

static int
queue_bit_rectangle(v_cmdbuffer *buffer, v_surface *surface, unsigned mask,
                    const struct pixel_rectangle *rectangle, enum command_kind kind)
{
    struct render_command *command;

    if (!buffer || (surface && (!surface_state(surface) || surface_state(surface)->owner != buffer_state(buffer)->owner
        || !surface_plane(surface_state(surface), mask))))
        return V_PARAM_ERROR;
    if (!rectangle->bounds.width || !rectangle->bounds.height)
        return V_SUCCESS;
    command = append_command(buffer, kind, surface);
    if (!command)
        return record_error(buffer);
    command->flags = mask;
    command->args.rectangle = *rectangle;
    return V_SUCCESS;
}

int
VL_Bitfill(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    struct pixel_rectangle rect = { 0 };

    rect.bounds.dst_x = x;
    rect.bounds.dst_y = y;
    rect.bounds.width = width;
    rect.bounds.height = height;
    return queue_bit_rectangle(buffer, NULL, 0, &rect, COMMAND_BIT_FILL);
}

int
VL_Bitblt(v_cmdbuffer *buffer, v_u16 x, v_u16 y, v_u16 width, v_u16 height, v_u16 sx, v_u16 sy)
{
    struct pixel_rectangle rect = { 0 };

    rect.bounds.dst_x = x;
    rect.bounds.dst_y = y;
    rect.bounds.src_x = sx;
    rect.bounds.src_y = sy;
    rect.bounds.width = width;
    rect.bounds.height = height;
    return queue_bit_rectangle(buffer, NULL, 0, &rect, COMMAND_BIT_COPY);
}

int
VL_BitfillPatOpaque(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask, v_u32 fg, v_u32 bg, v_u32 pat,
                    v_u32 enabled, v_u32 opaque, v_u32 length, v_u32 offset,
                    v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    struct pixel_rectangle rect = { 0 };

    if (!surface || (enabled && (!length || length > 32)))
        return V_PARAM_ERROR;
    rect.bounds.dst_x = x;
    rect.bounds.dst_y = y;
    rect.bounds.width = width;
    rect.bounds.height = height;
    rect.fg = (unsigned) fg;
    rect.bg = (unsigned) bg;
    rect.pattern = (unsigned) pat;
    rect.enabled = !!enabled;
    rect.opaque = !!opaque;
    rect.length = enabled ? (unsigned) length : 1;
    rect.offset = (unsigned) offset & 31u;
    return queue_bit_rectangle(buffer, surface, (unsigned) mask, &rect, COMMAND_BIT_FILL);
}

int
VL_BitfillPatTransparent(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask, v_u32 fg, v_u32 pat,
                         v_u32 enabled, v_u32 opaque, v_u32 length, v_u32 offset,
                         v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    return VL_BitfillPatOpaque(buffer, surface, mask, fg, 0, pat, enabled, opaque, length, offset,
                              x, y, width, height);
}

int
VL_BitfillNoPat(v_cmdbuffer *buffer, v_surface *surface, v_u32 mask, v_u32 fg,
                v_u16 x, v_u16 y, v_u16 width, v_u16 height)
{
    return VL_BitfillPatOpaque(buffer, surface, mask, fg, 0, 0, 0, 0, 1, 0, x, y, width, height);
}

static int
inside_scissor(unsigned encoded, unsigned coordinate)
{
    unsigned first = encoded >> 16;
    return (first >= 0x8000u || coordinate >= first) && coordinate < (encoded & 0xffffu);
}

static void
execute_bit_rectangle(struct openspeedy3d_context *context, const struct render_command *command)
{
    const unsigned *render = context->color.render;
    struct pixel_rectangle fill = command->args.rectangle;
    const ov_blit *bounds = &fill.bounds;
    struct openspeedy3d_surface *dst = surface_state(command->surface ? command->surface : context->destination);
    struct openspeedy3d_surface *src = NULL;
    unsigned mask = command->surface ? command->flags : context->destination_mask;
    v_u16 *output = surface_plane(dst, mask);
    const v_u16 *input = NULL;
    unsigned columns, rows, x, y, format, planes, alu;
    int rightward, downward;

    if (bounds->dst_x >= dst->width || bounds->dst_y >= dst->height)
        return;
    format = mask == V_SURFACE_Z_BUFFER ? V_PIXFMT_565 : dst->format;
    columns = clipped_extent(bounds->width, dst->width - bounds->dst_x);
    rows = clipped_extent(bounds->height, dst->height - bounds->dst_y);
    planes = render[OV_PLANE_MASK] & (ov_color_bytes(format) == 1 ? 0xffu : 0xffffu);
    alu = render[OV_ALU_MODE];
    if (command->kind == COMMAND_BIT_COPY) {
        src = surface_state(context->texture);
        if (bounds->src_x >= src->width || bounds->src_y >= src->height)
            return;
        input = surface_plane(src, context->texture_mask);
        columns = clipped_extent(columns, src->width - bounds->src_x);
        rows = clipped_extent(rows, src->height - bounds->src_y);
    } else if (!command->surface) {
        fill.fg = ov_pack_color(context->color.foreground, format);
        fill.bg = ov_pack_color(render[OV_BACKGROUND_COLOR], format);
        fill.pattern = render[OV_PATTERN];
        fill.enabled = render[OV_PATTERN_ENABLE];
        fill.opaque = render[OV_PATTERN_OPAQUE];
        fill.length = render[OV_PATTERN_LENGTH];
        fill.offset = render[OV_PATTERN_OFFSET];
    }

    downward = input == output && bounds->dst_y > bounds->src_y;
    rightward = input == output && bounds->dst_y == bounds->src_y && bounds->dst_x > bounds->src_x;
    for (y = 0; y < rows; ++y) {
        unsigned row = downward ? rows - 1 - y : y;
        unsigned dy = bounds->dst_y + row;
        v_u16 *target = output + dy * dst->width + bounds->dst_x;
        const v_u16 *source = input ? input + (bounds->src_y + row) * src->width + bounds->src_x : NULL;
        if (!inside_scissor(render[OV_SCISSOR_Y], dy))
            continue;
        for (x = 0; x < columns; ++x) {
            unsigned column = rightward ? columns - 1 - x : x;
            unsigned old = target[column], pixel = fill.fg;
            if (!inside_scissor(render[OV_SCISSOR_X], bounds->dst_x + column))
                continue;
            if (source)
                pixel = source[column];
            else if (fill.enabled && !((fill.pattern >> ((column + fill.offset) % fill.length)) & 1u)) {
                if (!fill.opaque)
                    continue;
                pixel = fill.bg;
            }
            target[column] = (v_u16) ((old & ~planes) | (ov_alu_value(alu, pixel, old) & planes));
        }
    }
}

static void
fill_surface(const struct openspeedy3d_surface *surface, const struct fill_region *fill)
{
    unsigned x, y;

    for (y = 0; y < fill->height; ++y) {
        v_u16 *row = fill->pixels + (fill->y + y) * surface->width + fill->x;
        for (x = 0; x < fill->width; ++x)
            row[x] = fill->pixel;
    }
}

static int
execute_raw_submission(struct openspeedy3d_cmdbuffer *buffer)
{
    unsigned capacity = buffer->count + 3u * buffer->raw_count;
    v_cmdbuffer *translated = VL_CreateCmdBuffer(buffer->public.verite, 0, (int) (capacity * 32u));
    struct openspeedy3d_cmdbuffer *scratch = buffer_state(translated);
    unsigned i;
    int result = V_SUCCESS;

    if (!scratch)
        return V_ALLOC_ERROR;
    for (i = 0; i < buffer->count && result == V_SUCCESS; ++i) {
        const struct render_command *source = &buffer->commands[i];
        if (source->kind == COMMAND_RAW_FIFO) {
            result = openspeedy_decode_fifo(translated, buffer->command_memory.v_addr + source->args.raw.first,
                                           source->args.raw.count);
        } else {
            struct render_command *copy = &scratch->commands[scratch->count++];
            *copy = *source;
            copy->flags |= COMMAND_BORROWED;
        }
    }
    if (result == V_SUCCESS) {
        result = execute_submission(scratch);
        if (result == V_SUCCESS)
            VL_ResetCmdBuffer(&buffer->public);
    }
    (void) VL_DestroyCmdBuffer(translated);
    return result;
}

static int
execute_submission(struct openspeedy3d_cmdbuffer *buffer)
{
    struct openspeedy3d_context *context = buffer->owner;
    struct openspeedy3d_surface *destination, *texture, *depth;
    unsigned src_func;
    unsigned z_mode, z_write;
    int result = V_SUCCESS;
    size_t i;

    if (buffer->raw_count)
        return execute_raw_submission(buffer);

    destination = surface_state(context->destination);
    texture = surface_state(context->texture);
    depth = surface_state(context->depth);
    src_func = context->src_func;
    z_mode = context->z_mode;
    z_write = context->z_write;

    /* Check destinations before executing any of this submission. */
    for (i = 0; i < buffer->count; ++i) {
        const struct render_command *command = &buffer->commands[i];
        if (command->kind == COMMAND_CONTEXT_INIT) {
            destination = NULL;
            texture = NULL;
            depth = NULL;
            src_func = V_SRCFUNC_NOTEXTURE;
            z_mode = V_ZBUFMODE_ALWAYS;
            z_write = V_ZBUFWRMODE_DISABLE;
        } else if (command->kind == COMMAND_INSTALL_DESTINATION) {
            destination = surface_state(command->surface);
        } else if (command->kind == COMMAND_INSTALL_TEXTURE || command->kind == COMMAND_CURRENT_TEXTURE) {
            texture = surface_state(command->surface);
        } else if (command->kind == COMMAND_INSTALL_DEPTH) {
            depth = surface_state(command->surface);
        } else if (command->kind == COMMAND_DEPTH_MODE) {
            z_mode = command->args.setting;
        } else if (command->kind == COMMAND_DEPTH_WRITE) {
            z_write = command->args.setting;
        } else if (command->kind == COMMAND_SOURCE_FUNCTION) {
            src_func = command->args.setting;
        } else if (command->kind == COMMAND_SURFACE_STRIDE) {
            unsigned role = command->args.setting >> 8;
            struct openspeedy3d_surface *plane = role == STRIDE_SOURCE ? texture
                                                    : role == STRIDE_DESTINATION ? destination : depth;
            if (plane && (command->args.setting & 0xffu)
                != (role == STRIDE_DEPTH ? plane->public.z_stride : plane->public.stride))
                return V_NOT_IMPLEMENTED;
        } else if (command->kind == COMMAND_BIT_FILL || command->kind == COMMAND_BIT_COPY) {
            if ((!command->surface && !destination) || (command->kind == COMMAND_BIT_COPY && !texture))
                return V_PARAM_ERROR;
        } else if (command->kind == COMMAND_TRIANGLE || command->kind == COMMAND_SEGMENT
                   || command->kind == COMMAND_WARP || command->kind == COMMAND_COMPOSITE
                   || command->kind == COMMAND_PARTICLES || command->kind == COMMAND_QSPANS) {
            if (command->kind == COMMAND_WARP && src_func == V_SRCFUNC_NOTEXTURE)
                return V_PARAM_ERROR;
            if (!destination || (src_func != V_SRCFUNC_NOTEXTURE
                                 && (!texture || texture == destination || texture->backing == destination
                                     || destination->backing == texture)))
                return V_PARAM_ERROR;
            if ((z_mode != V_ZBUFMODE_ALWAYS || z_write)
                && (!depth || depth->width != destination->width || depth->height != destination->height))
                return V_PARAM_ERROR;
        }
    }

    for (i = 0; i < buffer->count; ++i) {
        struct render_command *command = &buffer->commands[i];
        unsigned borrowed = command->flags & COMMAND_BORROWED;
        command->flags &= ~COMMAND_BORROWED;
        switch (command->kind) {
            case COMMAND_CONTEXT_INIT:
                context->destination = NULL;
                context->texture = NULL;
                context->depth = NULL;
                context->clamp = 0;
                context->destination_mask = V_SURFACE_FRONT_BUFFER;
                context->texture_mask = V_SURFACE_FRONT_BUFFER;
                context->destination_format = 0;
                context->texture_format = 0;
                context->src_func = V_SRCFUNC_NOTEXTURE;
                context->z_mode = V_ZBUFMODE_ALWAYS;
                context->z_write = V_ZBUFWRMODE_DISABLE;
                context->z_value = 0;
                ov_color_state_reset(&context->color);
                break;
            case COMMAND_INSTALL_DESTINATION:
                context->destination = command->surface;
                context->destination_mask = command->flags;
                context->destination_format = surface_state(command->surface)->format;
                context->color.render[OV_DST_BGR] = command->args.setting;
                break;
            case COMMAND_INSTALL_TEXTURE:
                context->texture = command->surface;
                context->texture_mask = command->flags & 7;
                context->texture_format = surface_state(command->surface)->format;
                context->clamp = command->args.texture.binding.clamp;
                context->color.render[OV_U_MULTIPLIER] = UINT_MAX;
                context->color.render[OV_V_MULTIPLIER] = UINT_MAX;
                context->color.render[OV_U_MASK] = UINT_MAX;
                context->color.render[OV_V_MASK] = UINT_MAX;
                if (command->flags & 0x200)
                    memcpy(context->texture_palette, command->args.texture.palette,
                           sizeof(context->texture_palette));
                if (!(command->flags & 0x100)) {
                    context->color.render[OV_SRC_BGR] = command->args.texture.bgr;
                    context->color.render[OV_SRC_NO_PAD] = command->args.texture.no_pad;
                    ov_color_bind_texture(&context->color, &command->args.texture.binding);
                }
                break;
            case COMMAND_INSTALL_DEPTH:
                context->depth = command->surface;
                break;
            case COMMAND_DEPTH_MODE:
                context->z_mode = command->args.setting;
                break;
            case COMMAND_DEPTH_WRITE:
                context->z_write = command->args.setting;
                break;
            case COMMAND_DEPTH_VALUE:
                context->z_value = command->args.setting;
                break;
            case COMMAND_UPLOAD: {
                struct openspeedy3d_surface *surface = surface_state(command->surface);
                unsigned offset = command->args.upload.y * surface->width + command->args.upload.x;
                unsigned row;
                for (row = 0; row < command->args.upload.height; ++row)
                    memcpy(command->args.upload.target + offset + row * surface->width,
                           command->args.upload.pixels + row * command->args.upload.width,
                           command->args.upload.width * sizeof(v_u16));
                break;
            }
            case COMMAND_SOURCE_FUNCTION:
                context->src_func = command->args.setting;
                break;
            case COMMAND_FILL:
                fill_surface(surface_state(command->surface), &command->args.fill);
                break;
            case COMMAND_FOREGROUND:
                context->color.foreground = command->args.setting;
                break;
            case COMMAND_ALPHA:
                context->color.foreground = (context->color.foreground & 0x00ffffffu)
                                            | (command->args.setting << 24);
                break;
            case COMMAND_BLEND_ENABLE:
                context->color.blend = command->args.setting;
                break;
            case COMMAND_BLEND_SRC:
                context->color.src_factor = command->args.setting;
                break;
            case COMMAND_BLEND_DST:
                context->color.dst_factor = command->args.setting;
                break;
            case COMMAND_RENDER_SETTING:
                context->color.render[command->args.render.kind] = command->args.render.value;
                break;
            case COMMAND_BLIT: {
                struct openspeedy3d_surface *surface = surface_state(command->surface);
                ov_blit_plane(command->args.blit.plane, surface->width, surface->height,
                              &command->args.blit.operation);
                break;
            }
            case COMMAND_RAW_FIFO:
                result = V_PARAM_ERROR;
                break;
            case COMMAND_SPRITE:
                if (!ov_sprite_walk(command->args.sprite.stream, command->args.sprite.bytes,
                                    command->args.sprite.address, command->args.sprite.capacity,
                                    write_sprite_run, command))
                    result = V_PARAM_ERROR;
                break;
            case COMMAND_FIFO_READ:
                result = execute_fifo_read(buffer->public.verite, command);
                break;
            case COMMAND_FIFO_INDEX_READ:
            case COMMAND_FIFO_INDEX_WRITE:
                result = execute_fifo_indexed(buffer->public.verite, command);
                break;
            case COMMAND_BIT_FILL:
            case COMMAND_BIT_COPY:
                execute_bit_rectangle(context, command);
                break;
            case COMMAND_CURRENT_TEXTURE:
                context->texture = command->surface;
                context->texture_mask = command->flags;
                context->texture_format = surface_state(command->surface)->format;
                context->color.render[OV_U_MASK] = command->args.coordinates.umask;
                context->color.render[OV_V_MASK] = command->args.coordinates.vmask;
                context->color.render[OV_U_MULTIPLIER] = command->args.coordinates.umult;
                context->color.render[OV_V_MULTIPLIER] = command->args.coordinates.vmult;
                break;
            case COMMAND_TEXTURE_PALETTE:
                memcpy(context->texture_palette, command->args.texture_palette, sizeof(context->texture_palette));
                break;
            case COMMAND_TEXTURE_FORMAT:
                context->texture_format = command->args.setting;
                break;
            case COMMAND_DESTINATION_FORMAT:
                context->destination_format = command->args.setting;
                break;
            case COMMAND_SURFACE_STRIDE:
                /* The software surface already uses the checked stride. */
                break;
            case COMMAND_CLAMP_AXIS: {
                unsigned mask = command->args.setting >> 8;
                context->clamp = (context->clamp & ~mask) | ((command->args.setting & 1u) ? mask : 0);
                break;
            }
            case COMMAND_STEREO_ODD:
                context->display_odd = command->surface;
                context->display_odd_mask = command->flags;
                context->next_eye_odd = 1;
                break;
            case COMMAND_STEREO_EVEN:
            case COMMAND_DISPLAY:
            case COMMAND_SWAP: {
                struct openspeedy3d_surface *state = surface_state(command->surface);
                if (command->kind == COMMAND_SWAP) {
                    v_u16 *plane = state->pixels;
                    v_u32 address = state->public.front_buf_addr;
                    state->pixels = state->back;
                    state->back = plane;
                    state->public.front_buf_addr = state->public.back_buf_addr;
                    state->public.back_buf_addr = address;
                }
                if (command->flags & 0x100u) {
                    v_frame_timing timing;
                    timing.Width = state->width;
                    timing.Height = state->height;
                    timing.Linebytes = state->public.linebytes;
                    timing.RefreshRate = command->args.setting;
                    timing.ScrnFmt = state->format;
                    if (V_Frame(buffer->public.verite, NULL, &timing) < 0) {
                        result = V_NOT_IMPLEMENTED;
                        break;
                    }
                }
                context->display = command->surface;
                context->display_mask = command->flags & 7u;
                context->display_odd = NULL;
                result = openspeedy_present(buffer->public.verite, state->width, state->height,
                                            surface_plane(state, context->display_mask), state->format,
                                            context->palette);
                break;
            }
            case COMMAND_SET_PALETTE:
                memcpy(context->palette + command->args.palette.start, command->args.palette.colors,
                       command->args.palette.count * sizeof(v_u32));
                if (context->display && context->display->pixel_type == V_PIXFMT_8I) {
                    struct openspeedy3d_surface *state = surface_state(context->display);
                    result = openspeedy_present(buffer->public.verite, state->width, state->height,
                                                surface_plane(state, context->display_mask), state->format,
                                                context->palette);
                }
                break;
            case COMMAND_WAIT_DISPLAY:
                if (context->display && context->display_odd) {
                    struct openspeedy3d_surface *state = surface_state(context->next_eye_odd
                                                                       ? context->display_odd : context->display);
                    unsigned mask = context->next_eye_odd ? context->display_odd_mask : context->display_mask;
                    result = openspeedy_present(buffer->public.verite, state->width, state->height,
                                                surface_plane(state, mask), state->format, context->palette);
                    if (result == V_SUCCESS)
                        context->next_eye_odd = !context->next_eye_odd;
                }
                break;
            case COMMAND_SYNC:
                result = openspeedy_fifo_reply(buffer->public.verite, 0xfffffffful);
                break;
            case COMMAND_FRAME_MARKER:
                context->frame = command->args.setting;
                break;
            case COMMAND_TIMER_RESET:
                memset(context->timers, 0, sizeof(context->timers));
                break;
            case COMMAND_TIMER_START: {
                struct render_timer *timer = &context->timers[command->args.setting];
                if (!timer->running) {
                    timer->started = clock();
                    timer->running = 1;
                }
                break;
            }
            case COMMAND_TIMER_STOP: {
                struct render_timer *timer = &context->timers[command->args.setting];
                stop_render_timer(timer);
                break;
            }
            case COMMAND_TIMER_READ: {
                struct render_timer *timer = &context->timers[command->args.setting];
                double ticks;
                stop_render_timer(timer);
                /* September DOS VLIB converts the V1000 timer using 50 MHz divided by eight. */
                ticks = (double)timer->elapsed * 6250000.0 / CLOCKS_PER_SEC;
                result = openspeedy_fifo_reply(buffer->public.verite, ticks > 4294967295.0
                                              ? 0xfffffffful : (v_u32)ticks);
                break;
            }
            case COMMAND_FOREGROUND_CHANNEL: {
                unsigned shift = command->args.setting >> 8;
                context->color.foreground &= ~(255u << shift);
                context->color.foreground |= (command->args.setting & 255u) << shift;
                break;
            }
            case COMMAND_TRIANGLE:
            case COMMAND_SEGMENT:
            case COMMAND_WARP:
            case COMMAND_COMPOSITE:
            case COMMAND_PARTICLES:
            case COMMAND_QSPANS: {
                ov_texture sampler;
                const ov_texture *sample = NULL;
                ov_depth target_depth;
                const ov_depth *z = NULL;
                const ov_triangle *draw = &command->args.triangle;
                ov_triangle attributes;

                destination = surface_state(context->destination);
                if (context->src_func != V_SRCFUNC_NOTEXTURE) {
                    texture = surface_state(context->texture);
                    sampler.pixels = surface_plane(texture, context->texture_mask);
                    sampler.width = texture->width;
                    sampler.height = texture->height;
                    sampler.clamp = context->clamp;
                    sampler.format = context->texture_format ? context->texture_format : context->destination_format;
                    sampler.function = context->src_func;
                    sampler.palette = NULL;
                    sampler.packed_8bit = 0;
                    if (indexed_four(sampler.format)) {
                        sampler.format -= V_PIXFMT_4I_565 - V_PIXFMT_565;
                        sampler.palette = context->texture_palette;
                    }
                    sample = &sampler;
                    if ((command->kind == COMMAND_TRIANGLE || command->kind == COMMAND_SEGMENT) && !draw->has_uv) {
                        unsigned vertex;
                        attributes = *draw;
                        attributes.has_uv = 1;
                        for (vertex = 0; vertex < 3; ++vertex) {
                            attributes.uv[vertex].x = ov_signed_word(context->color.render[OV_DRAW_U]);
                            attributes.uv[vertex].y = ov_signed_word(context->color.render[OV_DRAW_V]);
                        }
                        draw = &attributes;
                    }
                }
                if (context->z_mode != V_ZBUFMODE_ALWAYS || context->z_write) {
                    depth = surface_state(context->depth);
                    target_depth.pixels = depth->depth;
                    target_depth.pitch = depth->width;
                    target_depth.mode = context->z_mode;
                    target_depth.write = context->z_write;
                    target_depth.constant = context->z_value;
                    z = &target_depth;
                }
                context->color.format = context->destination_format;
                if (command->kind == COMMAND_WARP)
                    ov_draw_warp(surface_plane(destination, context->destination_mask), destination->width,
                                 destination->height, destination->width, &command->args.warp,
                                 &context->color, sample, z);
                else if (command->kind == COMMAND_COMPOSITE)
                    ov_draw_composite(surface_plane(destination, context->destination_mask), destination->width,
                                      destination->height, destination->width, &command->args.composite,
                                      &context->color, sample, z);
                else if (command->kind == COMMAND_PARTICLES)
                    ov_draw_particles(surface_plane(destination, context->destination_mask), destination->width,
                                      destination->height, destination->width, command->args.stream.data,
                                      command->args.stream.count, &context->color, sample, z);
                else if (command->kind == COMMAND_QSPANS)
                    ov_draw_qspans(surface_plane(destination, context->destination_mask), destination->width,
                                   destination->height, destination->width, command->args.stream.data,
                                   command->args.stream.count, &context->color, sample, z);
                else if (command->kind == COMMAND_SEGMENT)
                    ov_draw_segment(surface_plane(destination, context->destination_mask), destination->width, destination->height,
                                    destination->width, draw, &context->color, sample, z,
                                    command->flags & SEGMENT_LAST_PIXEL,
                                    command->flags & SEGMENT_EDGE ? 2 : !!(command->flags & SEGMENT_ANTIALIAS));
                else
                    ov_draw_triangle(surface_plane(destination, context->destination_mask), destination->width, destination->height,
                                     destination->width, draw, &context->color, sample, z);
                break;
            }
        }
        command->flags |= borrowed;
        if (result != V_SUCCESS)
            break;
    }

    VL_ResetCmdBuffer(&buffer->public);
    return result;
}

static int
advance_submission(struct openspeedy3d_context *context)
{
    struct openspeedy3d_cmdbuffer *buffer = context->pending_head;
    int result;

    context->pending_head = buffer->pending_next;
    if (!context->pending_head)
        context->pending_tail = NULL;
    buffer->pending = 0;
    buffer->pending_next = NULL;
    result = execute_submission(buffer);
    if (result != V_SUCCESS)
        VL_ResetCmdBuffer(&buffer->public);
    buffer->completion = result;
    return result;
}

static int
finish_submissions(struct openspeedy3d_context *context)
{
    int result = V_SUCCESS;

    while (context->pending_head) {
        int next = advance_submission(context);
        if (result == V_SUCCESS)
            result = next;
    }
    return result;
}

int
VL_IssueCmdBuffer(v_verite *verite, v_cmdbuffer *cmdbuffer)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);
    int result;

    if (!verite || !buffer || verite->software != buffer->owner)
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    result = finish_submissions(buffer->owner);
    return result == V_SUCCESS ? execute_submission(buffer) : result;
}

int
VL_IssueCmdBufferAsync(v_verite *verite, v_cmdbuffer *cmdbuffer)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);
    struct openspeedy3d_context *context;

    if (!verite || !buffer || verite->software != buffer->owner)
        return V_PARAM_ERROR;
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    buffer->completion = V_SUCCESS;
    if (!buffer->count)
        return V_SUCCESS;
    context = buffer->owner;
    buffer->pending = 1;
    if (context->pending_tail)
        context->pending_tail->pending_next = buffer;
    else
        context->pending_head = buffer;
    context->pending_tail = buffer;
    return V_SUCCESS;
}

int
VL_QueryCmdBuffer(v_verite *verite, v_cmdbuffer *cmdbuffer)
{
    struct openspeedy3d_cmdbuffer *buffer = buffer_state(cmdbuffer);

    if (!verite || !buffer || verite->software != buffer->owner)
        return V_PARAM_ERROR;
    if (buffer->pending)
        (void) advance_submission(buffer->owner);
    if (buffer->pending)
        return V_CMDBUFFER_INUSE;
    return buffer->completion == V_SUCCESS ? V_CMDBUFFER_AVAIL : buffer->completion;
}


enum {
    STAT_POINTS, STAT_SEGMENTS, STAT_TRIANGLES, STAT_PIXELS, STAT_TEXTURE_BYTES, STAT_COUNT
};

static struct {
    unsigned long frames, total[STAT_COUNT], current[STAT_COUNT], peak[STAT_COUNT];
} counters;

void
VL_StatInit(void)
{
    memset(&counters, 0, sizeof(counters));
}

void
VL_StatNewFrame(void)
{
    unsigned i;

    for (i = 0; i < STAT_COUNT; ++i) {
        if (counters.current[i] > counters.peak[i])
            counters.peak[i] = counters.current[i];
        counters.current[i] = 0;
    }
    ++counters.frames;
}

static void
count_stat(unsigned index, unsigned long amount)
{
    counters.total[index] += amount;
    counters.current[index] += amount;
}

void
VL_StatNewPoint(void)
{
    count_stat(STAT_POINTS, 1);
}

void
VL_StatNewLineSeg(void)
{
    count_stat(STAT_SEGMENTS, 1);
}

void
VL_StatNewTriangle(void)
{
    count_stat(STAT_TRIANGLES, 1);
}

void
VL_StatNewPixel(void)
{
    count_stat(STAT_PIXELS, 1);
}

void
VL_StatNewTexMem(v_u32 bytes)
{
    count_stat(STAT_TEXTURE_BYTES, bytes);
}

void
VL_StatPrint(FILE *file)
{
    static const char *names[] = { "points", "line segments", "triangles", "pixels", "texture bytes" };
    unsigned i;

    if (!file)
        return;
    fprintf(file, "%lu frames\n", counters.frames);
    for (i = 0; i < STAT_COUNT; ++i) {
        unsigned long peak = counters.peak[i] > counters.current[i] ? counters.peak[i] : counters.current[i];
        fprintf(file, "%s: %lu total, %lu this frame, %lu peak\n", names[i], counters.total[i],
                counters.current[i], peak);
    }
}


static int
dump_fifo_words(FILE *file, const v_u32 *words, unsigned count, unsigned port)
{
    unsigned i;

    if (!file || (!words && count) || count > RAW_WORD_LIMIT || port > 3)
        return V_PARAM_ERROR;
    for (i = 0; i < count; ++i)
        if (fprintf(file, "%08lX\n", openspeedy_fifo_swap(words[i], port)) < 0)
            return V_PARAM_ERROR;
    return V_SUCCESS;
}

int
VL_ParseSpd3dCmdsFIFO(v_env_dmalist_entry *descriptors, FILE *file)
{
    return openspeedy_dump_fifo_descriptors(NULL, (v_u32)descriptors, file);
}

int
VL_ParseSpd3dCmdsDMA(v_u32 address, FILE *file)
{
    struct openspeedy_memory *entry;
    v_verite *verite = NULL;

    for (entry = registered_memory; entry; entry = entry->registered_next) {
        if (entry->pages && address >= entry->bus_address
            && address - entry->bus_address < entry->public.size_bytes) {
            if (verite && verite != entry->verite)
                return V_INVALID_CMDADDRESS;
            verite = entry->verite;
        }
    }
    return verite ? openspeedy_dump_fifo_descriptors(verite, address, file) : V_INVALID_CMDADDRESS;
}

void
VL_PrintFIFOList(FILE *file, v_cmdbuffer *public)
{
    const struct openspeedy3d_cmdbuffer *buffer = buffer_state(public);

    if (buffer)
        (void) dump_fifo_words(file, buffer->command_memory.v_addr, buffer->raw_count, V_WORD_FIFO_PORT);
}

void
VL_PrintDMAList(FILE *file, v_cmdbuffer *public)
{
    const struct openspeedy3d_cmdbuffer *buffer = buffer_state(public);
    unsigned i;

    if (!buffer || !file)
        return;
    for (i = 0; i < buffer->dma_count; ++i) {
        const v_dmalist_entry *entry = &public->dmastart_ptr[i];
        if (fprintf(file, "DMA %u: address %08lX, %lu bytes, port %lu\n", i, (v_u32) entry->addr,
                    entry->length & V_DMALENGTH_BITS, entry->length & 3ul) < 0)
            return;
    }
}
