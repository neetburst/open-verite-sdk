# GNU Binutils Vérité target

This overlay adds `verite-local-elf` to GNU Binutils 2.7. GAS writes big-endian ELF32 objects, GNU ld resolves relocations into `.uc` executables, and GNU objdump recognizes machine ID `0x3d32` with target name `elf32-verite`. The port covers scalar arithmetic and logic, shifts and comparisons, byte/halfword/word memory operations, conditional and direct or register-indirect jumps, `getpc`, pixel-register writes, scalar STEP, `stepv.xy`, `rdraw4`, and FILL instructions. See the [assembler and disassembler opcode table](include/opcode/verite.h) for supported mnemonics. Unrecognized instruction words appear as `.long` in disassembly. Register spellings `r0` through `r255` encode the literal register field.

Rendition's September 1996 build used a version of GNU tools with a local Vérité target. Binutils 2.7 was chosen as the public reconstruction base. The exact upstream revision used by Rendition remains unverified. The open RELA format supports `.word symbol` (absolute 32-bit addresses), `li` and `lui` with `%lo(symbol)` and `%hi(symbol)`, `jmp` and `jmpl` with signed 24-bit word addresses, and PC-relative signed word offsets of 16 or 24 bits. `.half` emits a big-endian 16-bit value. `.align N` aligns to `2^N` bytes. The archive establishes the executable format and instruction bytes. Historical `.o` relocation numbering and `.reginfo` record semantics still need evidence. [Official Binutils release archive](https://sourceware.org/pub/binutils/old-releases/)

The Vérité linker uses the generic static-link emulation with an ELF32 output script. It accepts a partial link with `-r`, resolves linker script symbols at the final link, and rejects branches to unaligned targets. The ELF dynamic-link hooks in the old GNU emulation require a different link hash and are outside this target's firmware build.

## Build on Windows with MSYS2

Unpack the official `binutils-2.7.tar.bz2` to a disposable source directory. Use Python 3 to apply the overlay once before configuring. The build uses a POSIX host compiler from the MSYS2 `msys` package repository, GNU Make, Bash, and the usual MSYS2 utilities. Use paths without spaces for the historical configure scripts.

```bash
python /path/to/sdk/risc-toolchain/binutils/apply.py /path/to/binutils-2.7

mkdir -p /path/to/build/binutils/tmp
cd /path/to/build/binutils
export TMPDIR="$PWD/tmp"
export CFLAGS='-std=gnu89 -O0 -fcommon'
export CC=gcc
/path/to/binutils-2.7/configure --host=i386-pc-cygwin32 --target=verite-local-elf
make -j8 CC="$CC" CFLAGS="$CFLAGS" all-binutils all-gas all-ld
```

The host name in this command selects the Cygwin support present in the 1996 configure scripts. It can build with a 64-bit MSYS host compiler. The target uses 32-bit Vérité instructions and addresses.

For MSYS2 packages unpacked into a workspace prefix, set `PATH` to include that prefix's `usr/bin` before the installed MSYS2 `usr/bin`. Set `BISON_PKGDATADIR` to the unpacked `usr/share/bison`. If the isolated compiler needs explicit header and Windows import-library search paths, set `CC` before configuring. Use the directory containing the host's imports `libadvapi32.a`, `libshell32.a`, `libuser32.a`, and `libkernel32.a` if those are missing from the isolated compiler's search path.

```bash
export PATH="$host_root/usr/bin:/usr/bin:$PATH"
export BISON_PKGDATADIR="$host_root/usr/share/bison"
export CC="gcc -isystem $host_root/usr/include -L$host_imports"
```

The corresponding Windows outputs are `gas/as.new`, `ld/ld.new`, and `binutils/objdump.exe`. Copy the first two as `as.exe` and `ld.exe`. On MSYS installations that implement configure-time symlinks by copying files, create a fresh build directory after changing the GAS overlay or refresh its generated `gas/targ-cpu.c` from `gas/config/tc-verite.c` in the patched source tree. Put the MSYS2 runtime on `PATH` when invoking the Windows tools from PowerShell. [End-to-end firmware smoke test](../README.md)
