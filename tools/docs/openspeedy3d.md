# Getting Started
OpenSpeedy3D is a 32-bit DOS programming interface for rendering with the September 1996 Speedy3D API. The library runs commands in software and stores the color and depth planes in DOS memory. You can draw offscreen, examine every pixel, or present the result through the VGA display path.

## What is the Vérité?
Rendition's Vérité combines a programmable RISC with a pixel engine. Applications send command words to the board and supply state such as the drawing target, texture, format, and clip rectangle. OpenSpeedy3D accepts the same high-level calls and interprets supported raw command words against software surfaces. A separate GNU toolchain builds programs for the RISC.

## What is OpenSpeedy3D?
The SDK provides the public platform header, the VLIB rendering header, and the 32-bit Watcom register-convention library. `vlib.lib` and `vlibr.lib` contain the same implementation. The library supplies all 173 VLIB functions in the September reference header and the 13 uppercase platform functions. Existing linked DOS executables need a new link from their application objects.

## Supported Platforms
Use a 32-bit DOS application running under a compatible DOS extender. The supplied probes use CauseWay and run in FreeDOS. DOS VGA presentation uses mode 13h at 320 by 200. Larger logical draws can still use their original dimensions and pitch. The library reduces the display image as it transfers pixels to VGA.

## The Build Environment
### Setting up your compiler
Use Open Watcom with the 32-bit DOS compiler, linker and librarian. Install the CauseWay stub in `binw/cwstub.exe`. Run the following in PowerShell from the SDK repository.

```powershell
./sdk/build.ps1 -Target OpenSpeedy3D -WatcomRoot C:/OpenWatcom
```

### Includes
Add the generated `include` directory to the compiler's include search path. Include `vlib/vlib.h` for rendering. The rendering header includes `spd3d/spd3d.h`. You can include the platform header directly when you only need board and transfer calls.

### Libraries
Link the generated `vlib.lib` or `vlibr.lib` with the 32-bit application. The probes in the output directory illustrate the compile and link conventions. Run `SDKPROBE.EXE` to check the library and extender before testing drawing calls.

# Hello Triangle
This example makes one color surface, clears it, draws an opaque triangle, and reads back the result. A single offscreen buffer is sufficient. Add a front and back buffer when you are ready to display a sequence of frames.

## Some Bookkeeping
Allocate a `v_verite` in the application and keep it alive as long as any command buffer or surface created from it exists. An open result of `V_OPEN_OK` means the context is ready. Other platform and VLIB calls have their own documented return values.

```c
v_verite board;
v_cmdbuffer *commands;
v_surface *surface;

if (V_OpenVerite(&board, NULL) != V_OPEN_OK)
    return 1;
commands = VL_CreateCmdBuffer(&board, 0, 0);
surface = VL_CreateSurface(&board, V_SURFACE_FRONT_BUFFER,
                           V_PIXFMT_565, 64, 48);
if (!commands || !surface) {
    V_CloseVerite(&board);
    return 2;
}
```

## Writing Error Checks
Check a return value when you record each command and again when you submit the buffer. A command may fit in the list and still fail when an earlier state change binds an incompatible surface. Use `VL_ResetCmdBuffer` to discard recorded work when a batch should be rebuilt. A pending asynchronous list must finish before it can be reset or destroyed.

## Initializing OpenSpeedy3D
`VL_ContextInit` places initialization in the same stream as drawing state. Install your drawing target after that command. Choose `V_SURFACE_FRONT_BUFFER` for one offscreen color plane and `V_SURFACE_Z_BUFFER` when you need depth. Binding a surface does not clear it.

```c
#define XYPOS(i) ((v_u32) (i) << 16)

if (VL_ContextInit(commands) != V_SUCCESS ||
    VL_InstallDstBuffer(commands, surface) != V_SUCCESS ||
    VL_FillSurface(commands, surface, V_SURFACE_FRONT_BUFFER,
                   0, 0, 64, 48, 0) != V_SUCCESS ||
    VL_SetFGColorARGB(commands, 0xffff0000UL) != V_SUCCESS ||
    VL_TriangleFill(commands, XYPOS(8), XYPOS(8),
                    XYPOS(40), XYPOS(8),
                    XYPOS(8), XYPOS(32)) != V_SUCCESS ||
    VL_IssueCmdBuffer(&board, commands) != V_SUCCESS) {
    V_CloseVerite(&board);
    return 3;
}
```

## Issuing the Command Buffer
The call to `VL_IssueCmdBuffer` finishes the work and clears the submitted list on success. Draw state can carry into a later batch. `VL_IssueCmdBufferAsync` queues the work. Query the list with `VL_QueryCmdBuffer` until it completes. On the software backend, querying can service an older list on the same board. Keep the referenced surfaces until completion.

## Shutting Down the Vérité
Read the front plane with `VL_ReadSurface`. The output pitch is a byte count and includes any padding after each row. When you pass the address of a null data pointer, free the resulting allocation when you have finished with it. Destroy the list and surfaces before closing the context. Closing also restores a video mode changed by the SDK.

# Modifications to Hello Triangle
The following changes build on the same command sequence. Add one change at a time and check the pixels before combining effects.

## Modification One: Displaying the Front Plane
`VL_DisplaySurface` queues a VGA presentation of the front plane. You can also select a managed surface address with `VL_SetDisplayBase`. The title screen can use an indexed surface and a palette loaded with `VL_SetPalette`. For two planes, `VL_SwapDisplaySurface` queues a change of front and back roles. When using two stereo addresses, a display wait advances the software eye selection. This is VGA presentation through the emulator or the system VGA aperture. It does not provide synchronized stereo hardware.

## Modification Two: Drawing a Texture Mapped Triangle
Allocate a power-of-two surface and upload its pixels using `VL_FIFO_LoadSurface` or `VL_DMA_LoadSurface`. Both calls accept the actual row pitch. Bind the surface with `VL_InstallTextureMap` and select `V_SRCFUNC_REPLACE` for a first texture test. `V_FIFO_XYUV` carries normalized signed 16.16 texture coordinates. Coordinate 0 selects the first texel. Coordinate 1 wraps unless the corresponding clamp is enabled.

Use `VL_SetSrcFilter` to choose point or bilinear sampling. The packed indexed texture formats store the even texel in the upper nibble and the odd texel in the lower nibble. Set the 16 palette entries before binding with the matching RGB565, ARGB4444, or ARGB1555 palette format.

## Modification Three: Z Buffering and Perspective Correction
Add a depth plane and install it with `VL_InstallZBuffer`. Initialize it with a far value in the high-level fill before drawing. Set the comparison and write policy separately. When comparing with `V_ZBUFMODE_LT`, a nearer unsigned Z value passes. Use `V_FIFO_XYZUVQ` when the triangle supplies both Z and reciprocal Q. Z words represent unsigned 16.16 values. Q carries a reciprocal weight with 24 fractional bits.

`VL_QNormalize` takes three IEEE single-precision bit patterns and scales the reciprocal weights together. It is not needed for vertices that already contain the intended fixed-point Q. Weighting texture coordinates by Q is independent from comparing Z against the depth plane.

## Modification Four: Alpha Blending
Use ARGB in `VL_SetFGColorARGB`, or supply alpha separately through `VL_SetA`. Set both blend factors explicitly. Source alpha and inverse source alpha provide ordinary foreground-over blending. The alpha value comes from the texel for replacement, from both inputs for modulation, and from the diffuse color for decal.

RGB565 contains no stored alpha. Select ARGB4444 or ARGB1555 when the target or source needs stored alpha. A texture key supplies a transparent sample. Enable alpha rejection explicitly when you need a sample to leave both color and depth untouched.

## Modification Five: Drawing Other Primitives
Fixed-point lines, polylines, antialiased edges, centered rectangles and spans have their own calls. A centered rectangle takes its width and height in 16.16 units. Integer lines accept packed coordinates and a last-pixel flag. Use the affected output pixels to check how neighboring primitives share an edge before relying on any particular hardware rounding.

Warp consumes a U and V pair per output pixel. Particles consume packed position, packed extent, Z and ARGB words. QSpan has four shared slopes followed by six words per scanline and a terminator. The typed calls validate the payload and take an ordered snapshot for submission.

# The Command Lists
For most drawing, build the list through the VLIB calls. Raw packets are useful when an application generates batches itself or must use an existing FIFO stream. Treat every header, packet count, relative address and descriptor length as part of the interface. An incorrect word count can make the next command look like pixel data.

## Addresses and Word Lanes
The `front_buf_addr`, `back_buf_addr`, and `z_buf_addr` fields identify bytes in managed software planes. Compute offsets using the pitch published for the particular plane. Registered DMA addresses map to `VL_AllocLockedMem` allocations or memory objects known to the context. Arbitrary host addresses have no physical Vérité address in this SDK.

The low two bits of a data descriptor select a FIFO lane arrangement. Use the word lane for command headers and vertex words. The byte and short lanes are useful for 8-bit and 16-bit pixel transfers. The transport must apply the selected lane order once per transferred word. Do not separately reorder the same pixel payload by hand.

## Building a Raw List
`VL_AddToCmdList` reserves command words inside a software list. `VL_AddDMACmd` attaches a payload using a selected lane. `VL_AddToCmdAndDMAList` also updates a caller's list pointer if an overflow handler rotates buffers. Code that writes standard packets should bound-check its word counts before reserving space.

```c
v_u32 *words = VL_AddToCmdList(commands, 8);
if (!words)
    return 4;
words[0] = 0x1004;                 /* destination base */
words[1] = surface->front_buf_addr;
words[2] = 0x3013;                 /* foreground ARGB */
words[3] = 0xffff0000UL;
words[4] = 31;                     /* BITFILL */
words[5] = (2UL << 16) | 3;         /* x, y */
words[6] = (5UL << 16) | 4;         /* width, height */
words[7] = V_FIFO_SYNC_AND_RESPOND;
```

## FIFO and DMA Submission
Use `V_IssueCommandsFIFO` with host pointers for a descriptor list you own. Use the DMA entry points when providing registered software bus addresses. The final descriptor is a link with a zero address. A descriptor can end within a packet as long as the remaining words follow in the same stream. A registered descriptor list must stay within the bounds of its backing memory.

`V_ReadFifoStatus` reports the number of ready output words and the available input capacity. `V_ReadData` reads replies in the requested lane arrangement. Use asynchronous request polling to advance and observe DMA work. A raw synchronization reply is a stream delimiter. Applications should not assume the same reply word on every historical firmware build.

# Attributes Not Covered in the Example
Set scissor bounds before submitting a batch that might cross a target boundary. Use `V_SCISSORX` or `V_SCISSORY` to encode the exclusive maximum. Texture fog, dithering, and chroma key interact with format conversion and can change the packed pixel even when the primitive covers the same location.

Surface aliases must refer to managed storage. The library cannot interpret arbitrary graphics board addresses. The SDK software paths, standalone RVUX rendering checks, and native Vérité board behavior have distinct verification records.

# Optimizations
Keep surface allocations, texture uploads, and command submission separate. Reuse an application staging buffer only after the function has copied its source or the relevant request has completed. Batch state changes together with the primitives that use them. A callback configured for command overflow can rotate to a free list whose capacity already accommodates the next packet.

## Checking Your Work
Run the triangle probe for coverage and the texture probe for uploaded sample colors. Run the depth and alpha probes before a change to state handling. `PLATFRM.EXE` verifies descriptor submission, transfers, and VGA mode restoration. `COVERAGE.EXE` verifies surface aliasing and the specialized drawing packets. Consult the repository evidence index for standalone RVUX comparisons.
