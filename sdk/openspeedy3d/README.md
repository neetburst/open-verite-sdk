# OpenSpeedy3D

OpenSpeedy3D builds MIT-licensed Watcom OMF libraries and headers for 32-bit DOS. The library exposes all 173 September 1996 VLIB functions and all 13 uppercase platform entry points. Its software renderer draws flat, shaded, and textured primitives into offscreen RGB332, A8, RGB565, ARGB4444, and ARGB1555 buffers. Packed four-bit indexed textures expand through a 16-entry RGB565, ARGB4444, or ARGB1555 palette.

| Path | Purpose |
| --- | --- |
| `include/openspeedy3d/scaffold.h` | Scaffold probe declaration |
| `include/spd3d/spd3d.h` | DOS context, pixel formats, display controls, and FIFO and DMA declarations |
| `include/vlib/vlib.h` | Surface, command buffer and drawing declarations |
| `src/vlib.c` | Offscreen context, storage, ordered commands and readback |
| `src/platform.c` | DOS platform calls, FIFO packets, and software DMA descriptors |
| `src/presentation.c` | DOS VGA presentation and mode restore |
| `tests/sdkprobe.c` | DOS link probe for the scaffold symbol |
| `tests/triangle.c` | DOS rendering probe with a 12×12 framebuffer oracle |
| `tests/texture.c` | DOS texture upload, binding, and pixel readback probe |
| `tests/platfrm.c` | DOS platform calls, raw packet transfers, VGA pixel readback, and mode restore |
| `tests/coverage.c` | DOS surface and VLIB rendering coverage probe |
| `build.ps1` | Builds the OMF libraries from source and links the DOS probes |

From the repository root, build with PowerShell and an Open Watcom installation that includes the 32-bit DOS target and the CauseWay stub at `binw/cwstub.exe`. [Open Watcom](https://github.com/open-watcom/open-watcom-v2) · [CauseWay documentation](https://open-watcom.github.io/open-watcom-v2-wikidocs/cw.html)

```powershell
& .\sdk\openspeedy3d\build.ps1 -WatcomRoot 'C:\OpenWatcom' -OutputDirectory .\out\open-sdk\openspeedy3d
```

Set `WATCOM` to omit `-WatcomRoot`. The output directory receives `vlib.lib`, the same library under the historical retail filename `vlibr.lib`, public headers, the MIT license, and the DOS probes. The probes include the CauseWay stub supplied by the toolchain. `SDKPROBE.EXE` checks linking, `TRIANGLE.EXE` checks flat and shaded primitives, `TEXTURE.EXE` checks affine textures, `DEPTH.EXE` checks perspective and depth, and `ALPHA.EXE` checks blending and writes RGB565 captures. `ASYNC.EXE` checks submission and callbacks. `EFFECTS.EXE` checks clipped draws, fog, dithering, chroma and alpha rejection, filtering, blits, and the 8-bit formats. `PLATFRM.EXE` checks FIFO and DMA submission, page lookup, raw FIFO pixel transfers, and VGA presentation, blanking, and mode restore in FreeDOS. `COVERAGE.EXE` checks additional VLIB surface operations and drawing primitives.

## Rendering contract

Open a context with `V_OpenVerite(&verite, NULL)` and close it with `V_CloseVerite`. Use `V_SURFACE_FRONT_BUFFER` and `V_PIXFMT_565` for the software surface. `VL_FillSurface` takes the native RGB565 pixel in the low 16 bits, `VL_SetFGColorARGB` takes a packed ARGB value, and `VL_TriangleFill` takes signed 16.16 coordinates passed through the historical unsigned words.

`VL_Triangle` takes three consecutive vertices. `VL_Tristrip` expects `tri_count + 2` consecutive vertices, and `VL_Trifan` expects `vert_count` consecutive vertices. `VL_VertexSize` returns the byte size for supported vertex formats. XY uses the foreground color. The packed RGB formats interpolate the low 24 color bits per vertex.

`VL_IssueCmdBuffer` executes a submission synchronously and clears the command list. The installed destination and foreground color carry over to subsequent submissions. `VL_ReadSurface` reads completed work and preserves the caller's row padding. Pass a null output pointer through `v_u32 **data` to request an allocation released with `free`.

Use `VL_LoadSurface` (`VL_FIFO_LoadSurface`) to queue an RGB332 (`V_PIXFMT_332`), A8 (`V_PIXFMT_8A`), RGB565, ARGB4444, or ARGB1555 upload with source pitch in bytes. Uploads start at the surface origin and copy the source pixels when queued. Bind a power-of-two surface with `VL_InstallTextureMap`, select `V_SRCFUNC_REPLACE`, and draw `V_FIFO_XYUV` vertices. U and V are normalized signed 16.16 values. Each axis wraps by default, and `VL_SetSurfaceClamp` sets flags captured at the next bind. `VL_SetSrcFilter` selects point or bilinear sampling. `V_SRCFUNC_NOTEXTURE` switches back to untextured rendering.

`V_FIFO_XYUVQ` and `V_FIFO_XYZUVQ` carry Q as an unsigned reciprocal weight with 24 fractional bits. The renderer interpolates UQ, VQ, and Q before dividing. Z is independent of Q. A vertex Z word or the default from `VL_SetZ` represents unsigned 16.16 depth. The DOS `v_xyzuvq.z` member retains its historical signed word type.

Create a separate `V_SURFACE_Z_BUFFER` surface or combine it with a 16-bit `V_SURFACE_FRONT_BUFFER`. Clear and read the depth plane with the depth mask. Bind it with `VL_InstallZBuffer` and set comparison and write state with `VL_SetZBufMode` and `VL_SetZBufWrMode`. Active depth uses a surface with the same dimensions as the color target.

Use `VL_SetBlendEnable` and select the factors with `VL_SetBlendSrcFunc` and `VL_SetBlendDstFunc`. Foreground alpha comes from `VL_SetFGColorARGB` or the signed 16.16 value passed to `VL_SetA`. `V_FIFO_KAXYZUVQ` supplies interpolated vertex alpha. Texture replace uses texel alpha, modulate combines texel and diffuse alpha, and decal retains diffuse alpha while using texel alpha to mix RGB.

Set `VL_SetScissorX` and `VL_SetScissorY` with `V_SCISSORX` and `V_SCISSORY` to clip triangles using inclusive left and top bounds and exclusive right and bottom bounds. Fog uses the interpolated `V_FIFO_KFXY` factor or the signed 16.16 factor from `VL_SetF`. Use `VL_SetDitherEnable` for coordinate-based RGB quantization and `V_DITHEROFFSET` with `VL_SetDitherOffset` to shift its pattern. `VL_SetSurfaceChromaKey`, `VL_SetSurfaceChromaColor`, and `VL_SetSurfaceChromaMask` apply on texture bind. Matching texels supply zero RGBA. For hard rejection, enable `VL_SetTranspReject` and set the threshold with `VL_SetAlphaThreshold`.

`VL_CopySurface` queues a clipped, overlap-safe raster operation within one selected plane. `V_ALUMODE_SRC` copies source pixels and the other ALU modes combine packed source and destination values. `VL_Bitfill` supports pattern, background, and plane masking. The VLIB API also supports pitched memory transfers, managed surface aliases, dots and lines, spans, centered rectangles, affine draws, warp, particles, QSpan, ARGB8888 host compositing, and compressed sprite uploads.

## DOS platform calls

`VL_DisplaySurface` and `VL_SetDisplayBase` present a software surface in fullscreen VGA mode 13h. `V_Frame` configures the logical image dimensions and display flags. The presentation path scales the image to 320×200 at the VGA mode's fixed timing. RGB565, ARGB1555, and ARGB4444 use an RGB332 palette for scanout. Indexed surfaces can use a palette set through `VL_SetPalette`. `V_CloseVerite` restores the previous VGA or VBE mode.

`V_IssueCommandsFIFO` and the synchronous and asynchronous `V_IssueCommandsDMA` forms decode descriptor lists into the software command queue. FIFO descriptors take host pointers and can link within the supplied list. DMA descriptors can link across software bus mappings from `VL_AllocLockedMem`. Each list ends with a link descriptor whose address is zero. Submission validates descriptor bounds and detects cycles. Asynchronous submission snapshots descriptor payloads before queuing work.

The decoder accepts the four FIFO lane orders, initialization, presentation, palette changes, memory transfers, register writes, geometry, masks and patterns, blits, scanline and texture operations, sprites, and timer and frame marker packets. Packed 4-bit indexed planes use byte-addressed transfers with the first index in the high nibble. A read returns zero for the unused low nibble at the end of an odd-width row. Geometry includes points, integer and typed lines, spans, rectangles, triangles, affine draws, warp, composites, particles, and QSpan. Reserved opcodes and the experimental `RLEHACK` packet return `V_NOT_IMPLEMENTED`. The `VL_ParseSpd3dCmdsFIFO` and `VL_ParseSpd3dCmdsDMA` diagnostics check descriptor transport and can dump the resulting words in hexadecimal.

`V_ReadFifoStatus` reports available input capacity and the count of ready output words. `V_ReadData` returns output words through the selected lane order. Query asynchronous work with `V_CurrentRequest`.

`V_Stride` and `V_Linebytes` use the Vérité stride encoding. `V_MemEndianSet` and `V_MemEndianGet` keep a per-context setting for API compatibility. `v_GetPhysicalPages` recognizes registered software DMA mappings. Arbitrary host addresses return `V_LOCK_PAGES_FAILED`. `VL_SetStereoDisplayBase` latches the two software planes. Consecutive display waits alternate which plane VGA presents. Hardware transport, stereo timing, and shutter synchronization remain open.

## Relinking September 1996 DOS objects

Use either library filename with existing Watcom 32-bit DOS register-convention OMF objects that call the implemented APIs. The context, command buffer, surface, and memory descriptors use the historical sizes. The software backend populates the command buffer's `verite` field and the surface's format, dimensions, and byte pitches. OpenSpeedy3D allocates the backing storage for command buffers and surfaces. Already-linked DOS executables need a new link from their application objects. [Compatibility register](../../compatibility/README.md)
