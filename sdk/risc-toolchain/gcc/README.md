# Vérité GCC provenance and calling convention

## Compiler evidence

The September 1996 `UCDE0920.ZIP` makefile gives the driver name `verite-local-elf-gcc`. Its build invokes the driver on preprocessed assembly (`.S`), then invokes `verite-local-elf-ld`. The `main.c` wrapper calls the assembly entry point and is excluded from the active object list. The April 1997 `CTRL3221.ZIP` makes the Central Services RISC helper with `vas` and `vld`. That makefile defines `vgcc` without using it in the active rules. Neither recipe gives a version banner or demonstrates the C code generator.

GCC 2.7.2.1 is an upstream baseline from the right period. GNU lists it in June 1996 and lists 2.7.2.2 in January 1997. The unmodified 2.7.2.1 tree has no Vérité target entry or backend. That establishes the need for a Rendition patch or a new target implementation. The historical compiler revision remains unidentified. [GNU release timeline](https://gcc.gnu.org/releases.html) · [GNU GCC 2.x sources](https://gcc.gnu.org/pub/gcc/old-releases/gcc-2/)

Run the audit with Python 3 on an externally extracted `REND` directory and any additional firmware ZIPs or files. It reads references in place and reports unreadable entries, ELF32 section names, and producer strings. Its optional upstream-source check confirms the local GCC version and counts target-name references.

```text
python sdk/risc-toolchain/gcc/audit-provenance.py --gcc-source /work/gcc-2.7.2.1 /reference/REND /reference/rendition-uc.zip
```

The audit found 100 big-endian Vérité ELF32 executable occurrences across the readable archive entries and the supplemental firmware collection. Eighty had symbol tables. None had compiler producer strings or `.comment`, `.debug*`, `.stab*`, or `.note*` sections. The September diagnostics and board reference archives were inspected from decrypted reference copies and added no target ELF files or producer markers. Three April ZIPs remain encrypted, with 348 entries. The readable development tree accompanies one incomplete ZIP fragment. A surviving `vgcc` or `verite-local-elf-gcc` binary reporting its version, a target source tree, or a Vérité object with attributable producer metadata could resolve the version.

## Reconstructed GCC driver

`build-driver.ps1` builds the genuine upstream GCC 2.7.2.1 driver from `gcc.c`, `obstack.c`, and `version.c`. It uses a 32-bit MinGW compiler to match the driver’s process-handle interface. The Win32 adapter quotes child arguments and translates exit status for the historical driver. Build inputs are the upstream GNU sources and the local host adapter. The GNU driver executable is GPL-licensed.

```powershell
pwsh -File sdk/risc-toolchain/gcc/build-driver.ps1 `
    -SourceDirectory 'out/verite-risc-toolchain/source/gcc-2.7.2.1' `
    -OutputDirectory 'out/verite-risc-toolchain/bootstrap' `
    -HostGcc 'out/classicube-toolchain/mingw32/bin/gcc.exe'
```

The driver reports `verite-local-elf` and `2.7.2.1`. With upstream GNU CPP in its `-B` directory, it preprocesses `.S` sources and forwards the child exit status. Assembly and linking require target GAS and LD. C compilation requires a Vérité `cc1` with a target backend.

## Calling convention evidence

The archived assembly dispatches FIFO packets with arguments in registers beginning at `a0`. In the symbolized V1000 `V10002D.UC`, `readelf -sW` names `_DispatchLoopEntry` and `Spr1` in `.text`. The instruction at `_DispatchLoopEntry` moves FIFO data to register 128, consistent with the named first-argument register. Its indirect call writes register 254. The last jump in `Spr1` uses register 254 as the jump target with no writable link destination. The following machine word is zero, the delay-slot `nop` used in the assembly.

| Operation | Encoding or location | Meaning |
| --- | --- | --- |
| First FIFO argument | `r128` | Corresponds to assembly alias `a0` in the dispatcher. |
| Relative call | Opcode `0x6a` with signed 24-bit word displacement | Target is based on `PC + 4`. Link value is `PC + 8` in `r254`. |
| Absolute call | Opcode `0x6e` with signed 24-bit word address | Link value is `PC + 8` in `r254`. |
| Indirect call | Opcode `0x6f` with link destination in bits 23–16 and target register in bits 7–0 | The observed dispatcher call uses `r254` as link destination. The instruction can select another destination. |
| Return | `0x6f0000fe` | Indirect jump through `r254` with the would-be link sent to read-only `r0`. |
| Delay slot | Word `0x00000000` for `nop` | The slot at `PC + 4` executes before transfer. |

The call encodings agree with the V2200 ISA evidence and the emulator's control-flow tests. The FIFO argument convention cannot establish a full C ABI. A GCC port still needs decisions or additional evidence for return values, register preservation, stack setup and alignment, excess arguments, structs, and varargs. Recover an original object or compiler output before advertising binary compatibility for any of those rules. [ISA provenance](../../../references/README.md) · [Vérité control-flow tests](https://github.com/neetburst/86Box-rend/blob/HEAD/src/video/rendition/v2x00/tests/test_control_flow.c)
