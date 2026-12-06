# Vérité RISC GNU toolchain reconstruction

## Historical build environment

| Reference in `REND.7z` | What it establishes |
| --- | --- |
| `96SEP/UCDE0920.ZIP`, `UCODE/MAKEFILE` | `verite-local-elf-gcc` preprocesses and assembles `.S` files. `verite-local-elf-ld` links the objects into `verite2d.uc`. The C source is excluded from the active object list. |
| `96SEP/UCDE0920.ZIP`, `UCODE/IFILE` | GNU linker target `elf32-verite`, architecture `verite`. Its DWARF section block matches GNU binutils 2.6 and 2.7. Its small-data section organization has parallels in GNU MIPS ELF scripts. |
| `97apr/CTRL3221.ZIP`, `CENTRAL/CSRISC.MK` | The active recipe runs `/usr/ccs/lib/cpp`, `/usr/local/bin/vas`, `/usr/local/bin/vld`, and `/usr/local/bin/vobjdump`. It declares `vgcc` separately. The `cpp` path and Sun make syntax point to Solaris. |
| `96SEP/UCUBE1_1.ZIP`, `SPD3D.UC` | The shipped image is big-endian ELF32, machine `0x3d32`, entry `0x1000`, with loadable code and data. Its `.reginfo` byte count is a multiple of 36, as are the counts in the five April 3221 V1000 and V2000 driver images. |

The original target binaries and their GNU target patches have not been located. The readable firmware images checked so far carry no compiler version marker. GCC 2.7.2.1 and GNU binutils 2.7 are period-correct upstream bases for reconstruction. The exact Rendition revisions remain unverified. [GCC release history](https://gcc.gnu.org/releases.html) · [GNU binutils old releases](https://sourceware.org/pub/binutils/old-releases/) · [Solaris programming tool paths](https://docs.oracle.com/cd/E19504-01/802-5758/6i9gbq8vt/index.html) · [GCC evidence](gcc/README.md)

## Build the GNU driver and preprocessor

Extract upstream GCC 2.7.2.1 and point both scripts at that source tree. They build GNU CPP and the original GCC driver with a host adaptation. The CPP build was verified with MinGW-w64 UCRT64. The driver uses 32-bit MinGW-w64. [GCC source archive](https://gcc.gnu.org/pub/gcc/old-releases/gcc-2/)

```powershell
$source = './out/verite-risc-toolchain/source/gcc-2.7.2.1'
$tools = './out/verite-risc-toolchain/tools'
& ./sdk/risc-toolchain/build-cpp.ps1 -SourceDirectory $source -OutputDirectory $tools
& ./sdk/risc-toolchain/gcc/build-driver.ps1 -SourceDirectory $source -OutputDirectory $tools
Copy-Item -LiteralPath "$tools/verite-cpp.exe" -Destination "$tools/cpp.exe"
$toolDirectory = (Resolve-Path -LiteralPath $tools).Path

& "$tools/verite-local-elf-gcc.exe" "-B$toolDirectory/" -E -P -nostdinc `
    ./sdk/risc-toolchain/tests/mailbox.S -o ./out/verite-risc-toolchain/mailbox.s
```

The build needs upstream GNU sources and the SDK repository. `REND.7z` supplies historical evidence only. Keep GNU license notices when distributing any GNU component built from upstream source.

## Assemble, link, and execute in RVUX

Build the [Binutils target](binutils/README.md), then copy its `as.exe`, `ld.exe`, and `objdump.exe` beside the GCC driver. From the repository root, with the MinGW-w64 UCRT64 compiler on `PATH` and a configured standalone RVUX build in `out/RVUX`, run the two-object mailbox check.

```powershell
$rvux = './out/RVUX'
$output = './out/verite-risc-toolchain'
$tools = (Resolve-Path -LiteralPath "$output/tools").Path
$driver = "$tools/verite-local-elf-gcc.exe"

& $driver "-B$tools/" -c sdk/risc-toolchain/tests/mailbox.S -o "$output/mailbox.o"
& $driver "-B$tools/" -c sdk/risc-toolchain/tests/mailbox_io.S -o "$output/mailbox_io.o"
& "$tools/objdump.exe" -dr "$output/mailbox.o"
& "$tools/ld.exe" -s -e risc_start -Ttext 0x1000 -Tdata 0x2000 -o "$output/mailbox.uc" `
    "$output/mailbox.o" "$output/mailbox_io.o"

gcc -std=c11 -I "$rvux/src/video/rendition/v2x00/include" `
    -c sdk/risc-toolchain/tests/rvux_smoke.c -o "$output/rvux-smoke.o"
g++ -static "$output/rvux-smoke.o" "$rvux/build/ucrt64-static/rdv2x/librdv2x.a" `
    -o "$output/rvux-smoke.exe"
& "$output/rvux-smoke.exe" "$output/mailbox.uc"
```

The probe checks that the linked ELF32 image executes at its entry point on the V1000 and V2200 profiles. A cross-object relative jump reaches `write_mailbox`, the jump's delay slot computes 42, and the target stores 42 to board memory before halting. The probe also checks an absolute relocation in the data segment. The link uses `-s` for the firmware image. With symbols retained, Binutils 2.7 can place empty relocation section offsets just past the end of the file, which current `readelf` warns about. The reconstructed relocatable objects use independently assigned relocation numbers.

## Open firmware

The open firmware in [`firmware/`](firmware/README.md) consumes a small FIFO drawing protocol and executes RGB565 scanline fills through the Vérité pixel engine. Its standalone RVUX probe uses the board host API to load the image, submit the same drawing commands through PIO and bus-master DMA, and compare the entire framebuffer on V1000 and V2200.

## Remaining work

The GAS and disassembler targets cover the documented instruction forms listed in the [Binutils target notes](binutils/README.md). Broader firmware compatibility still needs additional mnemonics, directives, relocations, and command implementations. The historical relocation numbering and `.reginfo` fields remain open. The surviving Rendition assembly build recipes and the open firmware build use preprocessing, assembly, and linking.
