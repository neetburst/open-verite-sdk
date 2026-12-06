# OpenSpeedy3D and OpenRRedline

These SDKs implement 32-bit DOS and Windows software rendering. Both support flat and Gouraud-shaded primitives, point and bilinear textures, Z16 depth buffering, alpha blending, scissor, fog, chroma key, dithering, and blits. OpenRRedline also supports GDI presentation in a window or borderless fullscreen.

| Directory | Contents |
| --- | --- |
| [openspeedy3d/](openspeedy3d/README.md) | DOS public headers, static library source, Open Watcom build, and DOS probes. |
| [openrredline/](openrredline/README.md) | Win32 public headers, source for both DLLs, i686 MinGW-w64 build, and Windows probes. |
| [shared/](shared/src/raster.c) | Software rasterizer with signed 16.16 vertices, pixel-center sampling, and a top-left edge rule. |
| [risc-toolchain/](risc-toolchain/README.md) | GNU assembler and linker for Vérité and original firmware verified on standalone RVUX. |

## Building from the repository root

Use PowerShell 7 with a 32-bit DOS-capable Open Watcom toolchain that includes the CauseWay stub and a 32-bit Windows MinGW-w64 toolchain. Pass the Open Watcom installation root and the MinGW-w64 `bin` directory.

```powershell
pwsh -File sdk/build.ps1 `
    -WatcomRoot 'C:\OpenWatcom' `
    -ToolchainBin 'C:\mingw32\bin' `
    -RunWindowsSmoke
```

By default the outputs go to `out/open-verite-sdk/openspeedy3d` and `out/open-verite-sdk/openrredline`. Set `-OutputDirectory` to choose another output root. Pass `-Target OpenSpeedy3D` or `-Target OpenRRedline` to build one SDK with its own toolchain. `-RunWindowsSmoke` runs Win32 linking, pixel, command queue, and presentation checks. Run `SDKPROBE.EXE`, `TRIANGLE.EXE`, `TEXTURE.EXE`, `DEPTH.EXE`, `ALPHA.EXE`, `ASYNC.EXE`, and `EFFECTS.EXE` in FreeDOS or another 32-bit DOS environment. The depth probe saves 128×96 `AFFINE`, `PERSP`, and `OCCLUDE` color and depth pairs with `.RAW` and `.Z16` extensions. The alpha probe saves 128×96 RGB565 captures named `OPAQUE.RAW`, `ALPHA4.RAW`, `MASK1.RAW`, `LAYERS.RAW`, and `MODULATE.RAW`.

## Standalone RVUX checks

The affine texture fixture verifies wrap and clamp on RVUX's V1000 and V2200 profiles. The 128×96 perspective and depth fixture also compares color and Z16 on the V2200 profile, including overlapping triangles submitted in both orders. It binds the V2200 seed table provided by standalone RVUX. The SDK probes also check that disabling depth writes preserves stored Z values.

The V2200 alpha fixture checks the same five RGB565 frames as the SDKs. It covers blending disabled, graded ARGB4444 alpha, an ARGB1555 cutout, an overlapping triangle with interpolated vertex alpha, and texture alpha modulated by diffuse alpha. The SDK probes also exercise decal mode and packed destination alpha.

From the repository root with the MSYS2 UCRT64 compiler on `PATH`, point `$rvux` at a standalone RVUX checkout and `$build` at its configured native build directory containing `libverite_host.a` and `rdv2x/librdv2x.a`.

```powershell
$rvux = 'out/RVUX'
$build = "$rvux/build/ucrt64-static"
$output = 'out/open-verite-sdk-rvux'
New-Item -ItemType Directory -Force $output | Out-Null
gcc -std=c11 -I "$rvux/native" -I "$rvux/bridge" -I "$rvux/src/video/rendition/v2x00/include" -c sdk/shared/tests/rvux_texture.c -o "$output/rvux_texture.o"
g++ -static "$output/rvux_texture.o" "$build/libverite_host.a" "$build/rdv2x/librdv2x.a" -o "$output/rvux_texture.exe"
& "$output/rvux_texture.exe"
gcc -std=c11 -I "$rvux/native" -I "$rvux/bridge" -I "$rvux/src/video/rendition/v2x00/include" -c sdk/shared/tests/rvux_depth.c -o "$output/rvux_depth.o"
g++ -static "$output/rvux_depth.o" "$build/libverite_host.a" "$build/rdv2x/librdv2x.a" -o "$output/rvux_depth.exe"
gcc -std=c11 -I "$rvux/native" -I "$rvux/bridge" -I "$rvux/src/video/rendition/v2x00/include" -c sdk/shared/tests/rvux_alpha.c -o "$output/rvux_alpha.o"
g++ -static "$output/rvux_alpha.o" "$build/libverite_host.a" "$build/rdv2x/librdv2x.a" -o "$output/rvux_alpha.exe"
Push-Location $output
try {
    & './rvux_depth.exe'
    & './rvux_alpha.exe'
} finally { Pop-Location }
```

## Command submission and overflow callbacks

OpenSpeedy3D exposes `VL_IssueCmdBufferAsync` and `VL_QueryCmdBuffer`. OpenRRedline exposes `V_IssueCmdBufferAsync` and `V_QueryCmdBuffer` from `verite.dll`. The software backends keep a FIFO queue per context and execute the work on the calling thread. A query on a pending buffer services the oldest submission in that context, then reports whether the requested buffer is still in use, is available, or completed with a validation error. Synchronous submission, pixel readback, and context shutdown drain older work. An outstanding batch owns its recorded commands and referenced surfaces until it completes.

The legacy `SetCmdBufferCallBack` and `GetCmdBufferCallBack` calls configure the callback used when recording runs out of space. The callback can submit the full buffer and return a reusable buffer from the same context. Win32 drawing functions update the `v_cmdbuffer *` supplied by the caller when a recording operation rotates to the callback result. The DOS drawing calls take a buffer pointer by value. Callers track changes to the current buffer themselves. `ASYNC.EXE` and `openrredline-async.exe` verify callback rotation, busy and available statuses, FIFO order, and pixel readback.

## Raw FIFO and DMA comparisons

The [raw packet fixture](shared/tests/fifo_pixels.h) uses one RGB565 oracle for both SDKs and standalone RVUX. It checks memory fill and upload, particles, ARGB compositing, QSpan, rectangles, and compressed sprites individually and as a 75-word burst. The RVUX run uses a local legacy firmware image supplied by the tester. The SDK-only run builds from the open sources and runs without that image.

```powershell
& ./sdk/shared/tests/build-fifo-check.ps1 -SdkDirectory ./out/open-verite-sdk `
    -OutputDirectory ./out/fifo-check -WatcomRoot C:/OpenWatcom `
    -ToolchainBin C:/mingw32/bin -RunWindows
```

Run the generated `FIFOPROB.EXE` in FreeDOS to test host-pointer FIFO and registered split-descriptor DMA. For the standalone RVUX comparison, also pass `-RvuxRoot`, `-NativeCompilerBin`, and `-ReferenceFirmware`. The open firmware's own [native test](risc-toolchain/firmware/README.md) runs its original command protocol independently.

## Compatibility and provenance

The DOS build provides `vlib.lib`, its retail filename `vlibr.lib`, and MIT-licensed headers. Watcom DOS objects using the September 1996 interfaces can be relinked against either library. The PE32 Windows DLLs expose all 192 public April 1997 build 3221 names at their original ordinals. Coverage of the software paths, known behavior limits, and native work are tracked in the status table. [API implementation status](API_STATUS.md)

The SDK code is licensed under the [MIT License](LICENSE). Use the archived SDK as a reference for observable contracts such as public names, data layouts, return values, and command behavior. Derive tests from those contracts using original fixtures. Design the implementation, internal structure, and build recipes independently. `REND.7z` stays outside the build inputs and SDK outputs.
