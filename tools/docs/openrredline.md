# Getting Started
OpenRRedline is an open implementation of the April 1997 x86 RRedline interface. It uses software rendering for the command stream, retains the rendered surfaces in memory, and presents through Win32 GDI. You can use it in a window or run the same drawing commands against an offscreen surface.

## What is the Vérité?
Rendition's Vérité accepts drawing and state commands through a hardware FIFO. The lower-level interface creates the device and manages its buffers. The rendering interface builds the commands that change state, transfer pixels, and draw primitives. OpenRRedline keeps this separation in its two libraries.

## What is OpenRRedline?
`verite.dll` provides the device, memory, display and command-buffer interfaces. `redline.dll` provides the VLIB rendering entry points. Both use the Win32 x86 calling convention, and the 58 and 134 public name and ordinal pairs respectively match April build 3221. Use the generated import libraries to link a new application.

## Supported Platforms
Build a 32-bit Windows executable. The native smoke probes and an isolated Windows 95 OSR2 guest exercise the DLLs. A call to open an offscreen context can use a null window handle. Pass an application window when GDI should display the front plane. Mode switching depends on the display modes that Win32 exposes to the calling system.

## The Build Environment
### Setting up your compiler
Use the i686 MinGW-w64 compiler for the libraries and probes. Run the following in PowerShell from the SDK repository.

```powershell
./sdk/build.ps1 -Target OpenRRedline -ToolchainBin C:/mingw32/bin
```

### Includes
Add the generated `include` directory to your compiler search path. Include `openrredline/redline.h` for rendering. The rendering header includes platform declarations from `openrredline/verite.h`. Use the header declarations to determine the exact parameter and return types.

### Libraries
Link against `libredline.dll.a` and `libverite.dll.a`. Put `redline.dll` and `verite.dll` beside the application executable for an application-local installation. The x86 DLL names are independent of the import library names. Run the supplied link test from the build directory before copying the DLLs into a test guest.

# Hello Triangle
This example uses one 64 by 48 RGB565 buffer. First open a context and allocate the command and color buffers. Then queue initialization, bind the destination, clear it, and draw. Read the resulting pixels to check the sequence before adding a window.

## Some Bookkeeping
Keep one `v_handle` per software context. A `v_cmdbuffer` is a handle and most rendering calls take its address. If an overflow callback rotates the command buffer, the library can update that handle. Keep the handle variable writable and use its current value on the next call.

```c
v_handle board = NULL;
v_cmdbuffer commands;
v_surface *surface = NULL;

if (VL_OpenVerite(NULL, &board) != VL_SUCCESS)
    return 1;
commands = V_CreateCmdBuffer(board, 0, 0);
if (!commands ||
    VL_CreateSurface(board, &surface, 0, 1, V_PIXFMT_565,
                     64, 48) != VL_SUCCESS) {
    VL_CloseVerite(board);
    return 2;
}
```

## Writing Error Checks
Check the result when you record commands and when you issue the list. A correctly sized command can still fail if a previous command selects an unavailable plane. `V_GetLastError` and `VL_GetLastError` return the last error recorded in the corresponding interface. Use the error callback in addition to checking return values.

## Initializing OpenRRedline
Record context initialization before binding a surface. A color clear sets packed native pixels. Foreground color uses ARGB. Give `VL_TriangleFill` three coordinate pairs in signed 16.16 units.

```c
#define XYPOS(i) ((v_u32) (i) << 16)

if (VL_ContextInit(&commands) != VL_SUCCESS ||
    VL_InstallDstBuffer(&commands, surface) != VL_SUCCESS ||
    VL_FillBuffer(&commands, surface, 0,
                  0, 0, 64, 48, 0) != VL_SUCCESS ||
    VL_SetFGColorARGB(&commands, 0xffff0000UL) != VL_SUCCESS ||
    VL_TriangleFill(&commands, XYPOS(8), XYPOS(8),
                    XYPOS(40), XYPOS(8),
                    XYPOS(8), XYPOS(32)) != VL_SUCCESS ||
    V_IssueCmdBuffer(board, commands) != V_SUCCESS) {
    VL_CloseVerite(board);
    return 3;
}
```

## Issuing the Command Buffer
`V_IssueCmdBuffer` completes a list and clears it on success. Use `V_IssueCmdBufferAsync` when you want to enqueue the work, then query availability with `V_QueryCmdBuffer`. Readback and synchronization can service pending work. Retain the application's surfaces and the current handle through completion.

## Shutting Down the Vérité
Read plane 0 of the offscreen buffer group with `V_ReadBuffer`. It copies rows into a pointer with an application-supplied byte pitch. Unlock a buffer or release its GDI handle before destroying it. Destroy the command buffer and surfaces, then call `VL_CloseVerite`. If the context changed the window or display mode, closing restores the saved settings.

# Modifications to Hello Triangle
The following changes add one rendering operation or state setting at a time. Use the same clear and readback after each change. A visible result is more useful if you can also check an offscreen pixel.

## Modification One: Switching Between Full Screen and a Window
Create a primary surface with a back plane for double-buffered drawing. `V_BltDisplayBuffer` can copy and scale a rectangle into the displayed area of a window. With null rectangles it uses the full source and destination surfaces. Set fullscreen display type to cover the desktop and use `V_SetDisplayMode` if you need to request a different resolution.

`VL_SwapDisplaySurface` queues a fullscreen flip. `VL_RestoreSurface` repaints retained pixels after a display restore. Stereo presentation alternates two software planes while the window dispatches timer messages. Refresh is approximate and there is no shutter synchronization.

## Modification Two: Drawing a Texture Mapped Triangle
Create a power-of-two texture surface. Use `VL_LoadBuffer` with a byte pitch to queue a snapshot of the texels. The source can be an ordinary host pointer or an offset inside a memory object known to the same context. Bind the texture and set the source function before issuing the triangle.

Choose `V_FIFO_XYUV` for affine texture coordinates or `V_FIFO_XYUVQ` when the vertices already carry Q. Addressing wraps by default. Set clamp and chroma properties on the surface before binding. `VL_SetSrcFilter` selects point or bilinear sampling.

For four-bit indexed textures, the upper nibble represents the even texel. Fill the 16 entries with `VL_SetSurfaceTexturePalette` and select the surface format for the intended RGB565, ARGB4444, or ARGB1555 interpretation. `VL_SetPalette` controls the visible color of indexed display pixels.

## Modification Three: Z Buffering and Perspective Correction
When a group has both color and depth, the depth plane is last. Install the depth plane and set its comparison and write states. Clear it to a far depth before the first draw. Packed vertices with a Z word supply unsigned 16.16 values. Vertices without Z use `VL_SetZ`. The two SDKs use different surface flags for depth. Use the constants in the header for the one you link.

Perspective interpolation uses reciprocal Q independently of depth. `VL_Triangle` takes three vertex pointers. `VL_TriangleNormQ` can normalize the three IEEE reciprocal inputs on the host. A strip or fan accepts a contiguous stream with the specified count and vertex type.

## Modification Four: Alpha Blending
Use ARGB for the foreground color and specify the source and destination factors independently. A solid color can use a constant alpha, and typed vertices can supply alpha per vertex. A texture can contribute alpha according to the source function.

The destination format controls whether alpha can be stored. RGB565 reads back as opaque when used for destination blending. Use ARGB4444 or ARGB1555 in a test that needs packed destination alpha. Alpha rejection occurs before the depth write for rejected texels.

## Modification Five: Host Inputs and Specialized Primitives
Fixed-point and integer line calls select their endpoint rules directly. Use the antialiased edge call for an edge pass and keep the triangle and edge commands in their intended order. A centered rectangle maps the full texture extent across its covered pixels.

`VL_Warp` reads one U and V pair per output pixel. `VL_Particles` reads a fixed record per rectangle. The QSpan call reads shared slopes plus scanline records. `VL_CompositeRect` accepts ARGB8888 host input and applies the current blend and texture state. The compressed sprite call uses address-relative byte runs with a terminating empty record.

# The Command Lists
You can use the typed rendering calls and reserve raw words in the same list. A raw token contains an opcode in the low word. Typed geometry uses the high word for its vertex format or flags. State tokens have a register selector, shift, and operation packed into the header. Check vertex size before reserving the words for a primitive.

## Addresses and Word Lanes
`V_GetBufferAddress` exposes the address of a managed plane. Treat it as a byte offset in the SDK's address space. Use `V_GetBufferLinebytes` for rows, and keep the buffer group alive through submission. A DOS physical address or a pointer to unrelated system memory does not name a Windows surface.

`V_AddToDMAList` records words from memory with a lane selector. Use the word lane for geometry and headers. For a transfer of RGB565 data the native short lane identifies the 16-bit ordering. The transport must apply the selected lane order once per transferred word. Transfer bounds and payload lengths are checked before the record is read.

## Building a Raw List
`V_AddToCmdList` reserves host-visible words and may replace the current command-buffer handle through the pointer passed to it. Do not retain the pointer to these words beyond reset or submission.

```c
v_u32 *words = V_AddToCmdList(&commands, 8);
if (!words)
    return 4;
words[0] = 0x1004;                 /* destination base */
words[1] = V_GetBufferAddress(surface->buffer_group, 0);
words[2] = 0x3013;                 /* foreground ARGB */
words[3] = 0xffff0000UL;
words[4] = 31;                     /* BITFILL */
words[5] = (2UL << 16) | 3;         /* x, y */
words[6] = (5UL << 16) | 4;         /* width, height */
words[7] = 8;                      /* synchronize */
```

## FIFO and DMA Submission
Complete each packet before submitting it. A DMA segment can supply part of a packet as long as the remaining words follow in the same stream. A raw packet assembler is responsible for emitting the actual payload and alignment specified by the opcode. The software decoder rejects incomplete or unsupported packets. Windows applications observe completion through the command-buffer API.

# Attributes Not Covered in the Example
Scissor registers are independent of the color and depth surfaces. Enable fog and dithering only when the intended drawing state calls for them, and submit the associated factors and colors before drawing. The renderer supports a range of native and indexed formats. Board-specific extensions, undocumented packet forms, and packed YUV surface formats may require separate support.

# Optimizations
Keep the number of state changes proportional to the objects drawn, and group primitives that use the same texture. Plan command lists so that one triangle or transfer can fit without an overflow callback. Use asynchronous lists to organize ownership and presentation, and query a buffer before reusing its list.

## Checking Your Work
Use the link, drawing, memory and display probes to check a build. The drawing probe checks RGB565 readback for packed commands and indexed textures. The platform probe checks the command queue, memory access, and error state. Consult the repository evidence index for comparisons against standalone RVUX and the tests run in Windows 95.
