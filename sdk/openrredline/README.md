# OpenRRedline

The x86 Win32 SDK draws flat, shaded, and textured primitives with depth and alpha blending. It can present primary surfaces to a Win32 window through GDI. It builds application-local `redline.dll` and `verite.dll` with GNU import libraries. `redline.dll` exports all 134 function names from April 1997 build 3221 at their original ordinals with the x86 `__cdecl` convention. Both DLLs also retain their OpenRRedline build markers.

| Path | Purpose |
| --- | --- |
| `include/openrredline/` | Headers for the two DLL interfaces |
| `src/verite/` | Software context, buffer allocation, command execution, readback, and exports |
| `src/redline/` | Surface and draw API wrappers, command recording, and exports |
| `tests/link_smoke.c` | Executable linked through both generated import libraries |
| `tests/triangle_smoke.c` | End-to-end RGB565 draw and pitched framebuffer verification |
| `tests/texture_smoke.c` | Texture upload, binding, and pixel readback probe |
| `tests/presentation_smoke.c` | Primary-surface GDI blit, fullscreen flip, and restore probe |
| `tests/drawing_smoke.c` | Address-based transfers, indexed warp, packet drawing, and error reporting |
| `tests/verite_smoke.c` | Memory, buffers, GDI access, command packets, and error reporting |
| `build.ps1` | i686 MinGW-w64 compile, link, header copy, and optional smoke run |

From the repository root, run PowerShell 7 with `i686-w64-mingw32-gcc.exe` on `PATH`, or supply its directory with `-ToolchainBin`.

```powershell
& .\sdk\openrredline\build.ps1 -OutputDirectory .\out\openrredline -RunSmoke
```

The output contains both DLLs, `libredline.dll.a`, `libverite.dll.a`, public headers under `include/openrredline/`, and the MIT license. `-RunSmoke` runs ten probes alongside the DLLs. The depth probe saves 128×96 RGB565 and Z16 frame pairs. The alpha probe saves five 128×96 RGB565 frames.

## Vérité pixel engine on standalone RVUX

Set `OPENVERITE_RVUX_WORKER` to the standalone `RVUX-Worker.exe` and `OPENVERITE_FIRMWARE` to `open-verite.uc` built from the [open firmware sources](../risc-toolchain/firmware/README.md). Run `openrredline-board.exe` alongside both built DLLs, or build with `-RunBoardSmoke` in that environment. The DLL launches a separate V2200 worker and boots the open firmware. OpenRRedline sets up triangle edges and interpolants on the host. The RISC submits `RDRAW4` spans to the pixel engine, and color, textures, and Z16 live in board VRAM. Buffer readback and GDI presentation fetch pixels from the board.

This mode supports RGB565 clears and triangles, 16-bit textures and A8 views, affine and perspective texture coordinates, point and bilinear sampling, blending, and Z16 reads and writes for hardware-compatible pitches. Unsupported commands fail submission. The standalone worker runs on modern Windows.

## Windows 95 PCI transport

Pass `-WatcomBin` to `sdk/openrredline/build.ps1` to build `OVPCI.VXD` and `OVPROBE.EXE` alongside the DLLs. Build the matching firmware with the `-Win95Pci` switch on `sdk/risc-toolchain/firmware/build.ps1`.

In the Windows 95 guest, use Standard Display Adapter (VGA), reboot, and place the VxD, the two DLLs, and `open-verite-pci.uc` in an 8.3 directory. The VxD refuses to start the open firmware while the adapter is in native display mode. `OVPROBE.EXE` writes the detected PCI identity, BARs, and acquisition result to `OVPCI.LOG`.

```bat
SET OPENVERITE_PCI_DRIVER=C:\OPENV\OVPCI.VXD
SET OPENVERITE_FIRMWARE=C:\OPENV\OPENPCI.UC
VBOARD.EXE
```

In this example, `OPENPCI.UC` and `VBOARD.EXE` are the guest filenames for `open-verite-pci.uc` and `openrredline-board.exe`. The PCI transport uses the adapter I/O BAR for firmware startup and FIFO traffic, and the PCI VRAM BAR for transfers. The V1000 and V2x00 have different PCI IDs and only V2x00 advertises a separate MMIO BAR. Both profiles use a conservative 2 MiB VRAM window, reserve the VGA aperture at the bottom, and place firmware above the render allocations.

This mode is experimental. It shares the existing host triangle setup and Vérité pixel-engine span dispatch with RVUX. Pixel state includes alpha rejection, dither, texture coordinate offsets, and non-power-of-two textures with clamped or explicitly masked coordinates. Native triangle setup, board DMA, additional proprietary FIFO commands, and direct scanout remain open. Use the PCI or worker environment variables to select a native transport explicitly. If initialization fails, the DLL reports an error instead of starting the software renderer. [Microsoft dynamic VxD loading](https://ftp.zx.net.nz/pub/mirror/ftp.microsoft.com/MISC/KB/en-us/141/146.HTM)

The board probe compares RGB565 and Z16 readback, checks an A8 texture with blending and alpha rejection, and exercises RGB565 palette lookup and textured QSpan submission. All checks passed with Standard VGA under Windows 95 OSR2 in 86Box on V1000 and V2200. Set `OPENVERITE_BOARD_FRAME` to save the probe's 32 × 24 RGB565 alpha test frame in little-endian order.

Quake II's Vérité renderer reached demo loading in PCI mode on both boards after the palette lookup change. It then reported a command-buffer error before producing a playable 3D frame. Full game texture validation remains open.

## Offscreen API slice

1. Open a software context with `VL_OpenVerite`. The offscreen path accepts a null window.
2. Allocate one RGB565 buffer with `VL_CreateSurface` using mask 0 and count 1. Create a software command buffer with `V_CreateCmdBuffer(handle, 0, 0)`.
3. Use `VL_InstallDstBuffer` to queue destination state. `VL_FillBuffer` clears a rectangle with a packed RGB565 pixel. Set the triangle color with `VL_SetFGColorARGB`, then pass signed 16.16 X and Y coordinates to `VL_TriangleFill`.
4. Submit with `V_IssueCmdBuffer` and copy rows with `V_ReadBuffer`. Readback accepts a destination pitch in bytes. Submission empties the command buffer and keeps the rendered state for later batches. `V_ResetCmdBuffer` drops pending commands.
5. Destroy the command buffer and surface before closing the context. Pending commands that explicitly reference a surface keep it alive until submission, reset, or command buffer destruction.

`VL_Triangle` takes three vertex pointers. `VL_Tristrip` expects `tri_count + 2` consecutive vertices, and `VL_Trifan` expects `vert_count` consecutive vertices. `VL_VertexSize` returns the byte size for supported vertex formats. XY uses the foreground color. The packed RGB formats interpolate the low 24 color bits per vertex.

For texturing, upload RGB332 (`V_PIXFMT_332`), I8 (`V_PIXFMT_8I`), A8 (`V_PIXFMT_8A`), RGB565, ARGB4444, or ARGB1555 data with `VL_LoadBuffer`. Four-bit indexed textures pack the first pixel of each byte in the upper nibble and use an RGB565, ARGB4444, or ARGB1555 palette. Supply ARGB entries with `VL_SetSurfaceTexturePalette` and bind the texture to queue the entries. The pitch is in bytes and copying starts at the surface origin. Supply a host address or a staging memory object from `V_AllocLockedMem` with an optional address inside it. `VL_LoadBuffer` snapshots the source at enqueue time, so it remains safe to release the staging object before submission.

A single-plane offscreen 16-bit allocation also supports an 8-bit texture view through the public surface descriptor. Set `pixel_fmt` to the 8-bit format and double `width` to preserve the allocation’s byte pitch. Upload and texture binding capture this layout when queued. Buffer-group calls retain the original layout.

The Display1 extension supplies video-memory accounting, allocation of the largest available RGB565 buffer at a requested width, and display-mode enumeration. `V_PointBufferGroup` can describe a layout at address zero or create a format-compatible view inside a live color plane. A zero-address layout descriptor reports its size and cannot be drawn to or locked. `VL_InstallTextureMapBasic` accepts rectangular views and uses the caller’s texture address state. A released view retains its backing storage while recorded commands still reference it.

Use `VL_SetSurfaceClamp` before binding a power-of-two surface with `VL_InstallTextureMap`. It defaults to wrapping on both axes. `V_FIFO_XYUV` vertices supply signed 16.16 normalized coordinates. `VL_SetSrcFilter` selects point or bilinear sampling. Use `V_SRCFUNC_NOTEXTURE` for subsequent untextured draws.

`V_FIFO_XYUVQ` and `V_FIFO_XYZUVQ` add perspective correction through the unsigned Q word with 24 fractional bits. Z is interpolated independently. Use a separate `V_SURFACE_Z_BUFFER` surface with count 1 or a combined RGB565 surface with count 2. Depth is the last buffer. `VL_FillBuffer` and `V_ReadBuffer` use its index for clears and readback. `VL_InstallZBuffer` binds the plane, `VL_SetZBufMode` sets comparison, and `VL_SetZBufWrMode` controls writes. Vertices without Z use the 16.16 default from `VL_SetZ`.

Use `VL_SetBlendEnable` and select the factors with `VL_SetBlendSrcFunc` and `VL_SetBlendDstFunc`. Foreground alpha comes from `VL_SetFGColorARGB` or the signed 16.16 value passed to `VL_SetA`. `V_FIFO_KAXYZUVQ` supplies interpolated vertex alpha. Texture replace uses texel alpha, modulate combines texel and diffuse alpha, and decal retains diffuse alpha while using texel alpha to mix RGB.

Set `VL_SetScissorX` and `VL_SetScissorY` with `V_SCISSORX` and `V_SCISSORY` to clip triangles using inclusive left and top bounds and exclusive right and bottom bounds. Fog uses the interpolated `V_FIFO_KFXY` factor or the signed 16.16 factor from `VL_SetF`. Use `VL_SetDitherEnable` for coordinate-based RGB quantization and `V_DITHEROFFSET` with `VL_SetDitherOffset` to shift its pattern. Set the surface chroma key, color, and mask before binding the texture. Matching texels supply zero RGBA. For hard rejection, enable `VL_SetTranspReject` and set the threshold with `VL_SetAlphaThreshold`.

`VL_CopyBuffer` queues a clipped, overlap-safe raster operation within one selected plane. `VL_Bitblt` uses the bound source and destination planes. `V_ALUMODE_SRC` copies source pixels and the other ALU modes combine packed source and destination values. `VL_Bitfill` supports the 32-bit pattern register, opaque or transparent background, pattern offset, and plane masking. `VL_MemWrite`, `VL_MemFill`, and their rectangular forms use addresses from `V_GetBufferAddress`. `VL_PointSurface` aliases a complete existing plane.

The drawing API includes fixed-point dots, typed and integer lines, polylines, antialiased edges, centered rectangles and squares, spans, affine copies, warp, particles, QSpan, and compressed sprite uploads. `VL_CompositeRect` accepts ARGB8888 host input and applies the current blend and texture state. Host drawing commands snapshot their input as they are recorded.

## Win32 presentation

1. Pass the application HWND to `VL_OpenVerite`. Create a 16-bit or indexed 8-bit `V_SURFACE_PRIMARY` surface. Buffer index zero is the front plane. A double-buffered primary surface also has a back plane at index one, which becomes the draw target. `VL_SetPalette` sets the colors used to display indexed pixels.
2. In windowed mode, call `V_BltDisplayBuffer` to copy a source rectangle to the primary front plane. Use null rectangle pointers to transfer the whole surfaces. A destination rectangle matching the entire window client area in screen coordinates also selects the whole front plane. The software blit uses nearest sampling for scaling and the primary front plane is presented to the client area using GDI.
3. Use `V_SetDisplayType(handle, V_FULLSCREEN_APP)` to cover the primary desktop with the application window. Queue `VL_SwapDisplaySurface` on a double-buffered primary surface, then submit. Return to `V_WINDOWED_APP` to restore the previous window style and bounds. Closing the context also restores its window.
4. Call `VL_RestoreSurface` after a repaint to present the retained primary front plane. Software surfaces keep their pixels across display type changes.

Fullscreen starts with a borderless window at the desktop resolution. `V_SetDisplayMode` can request a Win32 display mode, which is restored when the context leaves fullscreen. `VL_SetStereoDisplayBase` presents the two planes in alternation while the application dispatches window messages. The timer follows the desktop refresh rate approximately. Hardware retrace and stereo shutter synchronization require native hardware support.

## Raw FIFO and DMA submission

`V_AddToCmdList` reserves DWORDs for FIFO packet headers and inline data. A zero-word request returns the current cursor. Callers can write there within the available capacity and then commit those words with a nonzero reservation. `V_AddToDMAList` appends a copy of the supplied DWORDs with the requested FIFO byte ordering. Set the DMA entry count when creating the command buffer. The decoder reads across consecutive reservations and descriptors, including packets split between their headers and payloads. WORD FIFO writes carry RGB565 pairs with the first pixel in the upper halfword. SHORT FIFO descriptors use the source's native 16-bit pixel order.

The software decoder supports context and display controls, synchronization and frame markers, state setters, texture and display palettes, linear and rectangular memory writes, rectangular clears, compressed sprites, typed and integer primitives, blits, affine and warp drawing, composite rectangles, particles, QSpan, and lookup. Raw commands and SDK draw calls share the renderer and execute in recorded order. Submission validates the complete packet stream before rendering and allocates its reusable payload storage during validation.

Private RLEHACK, QLIGHT, and QAAZEDGE packets, timer responses, arbitrary masked state writes, specular state, and packed YUV formats remain open. DMA-list execution is software-backed. Board DMA, 32-bit destination surfaces, and exact original raster precision require further verification or implementation. The binaries import no C runtime DLL.

Archived headers, DLL exports, and example calls supplied compatibility facts. The command queue, software renderer integration, and triangle fixture were written independently. [Rendition RRedline Programming Guide](https://www2.vgamuseum.info/images/doc/rendition/pguide.pdf)
