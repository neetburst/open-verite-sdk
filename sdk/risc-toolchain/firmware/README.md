# Open Vérité raster firmware

This original firmware boots at `0x1000` and draws into a 64×48 RGB565 framebuffer at `0x4000` with a 128-byte pitch. It submits one hardware FILL per scanline and waits for the engine to finish before sending a reply. The program and its build consume the open toolchain and the three source units in this directory. `REND.7z` was used only as a reference.

| Opcode | Operation |
| --- | --- |
| `0` | Acknowledge and halt the RISC core. |
| `1` | Clear the full framebuffer to the supplied color. |
| `2` | Fill the requested rectangle. Clip its right and bottom edges to the framebuffer. Origins outside the framebuffer and zero extents produce no pixels. |

These commands consume six FIFO words in the order `opcode`, `x`, `y`, `width`, `height`, `RGB565`. Coordinates and dimensions are unsigned. The lower 16 color bits determine the pixel value. Each well-formed command replies with `0x4f4b`. An unknown opcode consumes the same six words and replies with `0x4552`.

OpenRRedline also uses commands `0x40` through `0x44` to program pixel registers, draw a span, synchronize, fill a caller-supplied VRAM rectangle, and expand byte indices through an RGB565 table in VRAM. Lookup consumes the table address, destination address, pixel count, and four indices per FIFO word in low-byte-first order. The RISC supplies the span coordinates, count, and interpolation registers to the Vérité pixel engine. The synchronization command echoes its opcode after the engine is idle. [Protocol header](protocol.h) · [OpenRRedline board mode](../../openrredline/README.md#vérité-pixel-engine-on-standalone-rvux)

## Build and run the standalone RVUX probe

Put the MSYS2 runtime and the MinGW-w64 UCRT64 compiler on `PATH`. Use the tools built in the [Vérité toolchain guide](../README.md) and a configured standalone RVUX checkout.

```powershell
$rvux = './out/RVUX'
$output = './out/verite-risc-toolchain/firmware'
& ./sdk/risc-toolchain/firmware/build.ps1 `
    -ToolchainDirectory ./out/verite-risc-toolchain/tools -OutputDirectory $output

gcc -std=c11 -Wall -Wextra -Werror -I "$rvux/native" -I "$rvux/src/video/rendition/v2x00/include" `
    -c sdk/risc-toolchain/tests/rvux_firmware.c -o "$output/rvux-firmware.o"
g++ -static "$output/rvux-firmware.o" "$rvux/build/ucrt64-static/libverite_host.a" `
    "$rvux/build/ucrt64-static/rdv2x/librdv2x.a" -o "$output/rvux-firmware.exe"
& "$output/rvux-firmware.exe" "$output/open-verite.uc"
```

The probe checks all 3,072 pixels and the surrounding guard bytes after each individual command and after a 72-word burst. It runs each check on V1000 and V2200 using PIO and PCI bus-master DMA. The DMA descriptors split packets across transfers. Physical-board behavior remains unverified.

For the [Windows 95 OpenRRedline PCI path](../../openrredline/README.md#windows-95-pci-transport), pass `-Win95Pci` to the firmware build. This produces `open-verite-pci.uc` with its entry at `0x1fc000` and its fixture framebuffer at `0x1fd000`. The relocation keeps both above the VGA aperture and the SDK's render allocations.
