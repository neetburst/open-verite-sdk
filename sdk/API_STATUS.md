# SDK implementation status

The current baselines are September 1996 Speedy3D and April 1997 RRedline build 3221. Counts measure callable entry points, including functions with partial behavior. The September rendering header declares 173 functions. The earlier total of 174 also counted its C++ linkage declaration. The platform count covers the 13 uppercase `V_` functions. The OMF library also provides `v_GetPhysicalPages` for registered software memory. The later public RRedline SDK and the older 1.x ABI are separate release milestones. [Implementation plan](../doc/hardware/rendition/OPEN_SDK_PLAN.md)

| Interface | Baseline | Present |
| --- | ---: | ---: |
| Speedy3D platform functions in `SPD3D.H` | 13 declarations | 13 |
| Speedy3D rendering functions in `VLIB.H` | 173 declarations | 173 |
| RRedline `verite.dll` | 58 named exports | 58 |
| RRedline `redline.dll` | 134 named exports | 134 |

| Family | Current coverage | Remaining work |
| --- | --- | --- |
| Context and command submission | Synchronous and cooperative asynchronous queues, overflow callbacks, registered software DMA addresses, and checked FIFO and DMA packet decoding for initialization, state, geometry, presentation, and pixel transfers. OpenRRedline supplies buffer locks, GDI access, and thread-local errors. | Experimental and device-private packets, physical SDK DMA, and integration with native firmware. |
| Surfaces and transfer | Front, back, and depth planes, aliases over managed planes, pitched memory transfers, overlap-safe blits, patterned fills, and compressed sprite uploads. DOS presents through VGA. Windows uses GDI and can request and restore Win32 fullscreen modes. | Wider legacy storage layouts, including 32-bit and packed YUV surfaces, plus hardware-timed stereo. DOS scales output to VGA mode 13h. Windows stereo alternation depends on the window message timer. |
| Rasterization | Typed triangles, strips and fans, lines and AA edges, spans, rectangles, affine copies, warp, particles, QSpan, and ARGB8888 host compositing. Includes point and bilinear sampling, packed four-bit texture palettes, depth, alpha, scissor, fog, chroma key, and dithering. | Hardware pixel-precision comparisons for every mode and format. |
| Native compatibility | DOS Watcom OMF relinking and Win32 name and ordinal parity for the two April DLLs. Custom API probes run in FreeDOS and Win95 OSR2. OpenRRedline runs RGB565 clears and textured, depth-tested triangles on the standalone RVUX V2200 pixel engine using open firmware. The fixed-surface FILL protocol passes PIO and DMA probes on V1000 and V2200. On both emulated chips, the Win95 PCI backend passed raw texture upload, textured and depth-tested rendering, A8 blending and rejection, QSpan, RGB565 lookup and VRAM readback. | Native Quake II gameplay, broader pixel and triangle engine command coverage, guest bus-master DMA, and physical Vérité validation. |

The vertex-size query returns byte counts for the supported draw formats. The software renderer interpolates color and vertex alpha at pixel centers, blends in 8-bit channels, and packs the result in the destination format. RGB565 reads as opaque when used as a blend input. The reference material establishes the vertex layouts and API behavior. Hardware captures are needed to characterize interpolation precision.

The software SDK RVUX verification uses V1000 and V2200 for affine textures and V2200 for perspective, depth, and alpha. The Win32 binary audit covers the names and ordinals of all 192 April 3221 exports. The SDKs use different depth-surface flags and different `VL_Triangle` signatures, matching their respective public declarations. [Standalone RVUX checks](README.md#standalone-rvux-checks)

The raw FIFO fixture checks all 512 pixels after memory fill and upload, particles, ARGB composite, QSpan, rectangle, and compressed sprite operations, then repeats the checks with a 75-word burst. It passed in FreeDOS, on the Windows host, in Windows 95 OSR2, and through PIO and split-descriptor DMA in standalone RVUX on V1000 and V2200. [Raw packet comparison](README.md#raw-fifo-and-dma-comparisons)

The open firmware is built with the Vérité GNU assembler and linker. Its span protocol sends draw and state instructions through the RISC, with texture sampling, depth tests, and framebuffer writes performed by the pixel engine. [Firmware and verification](risc-toolchain/firmware/README.md)
