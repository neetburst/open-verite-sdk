# Open Vérité SDK

<img src="assets/open-verite-sdk.svg" alt="Open Vérité SDK" width="144">

**OpenSpeedy3D and OpenRRedline**

**Programming Guides and Validation Tools**

*(including Vérité RISC programming)*

## 1. Introduction

This repository contains independent implementations of the September 1996 Speedy3D API for DOS and the April 1997 build 3221 RRedline API for Windows. Both SDKs run against a software rendering backend. The RISC toolchain builds separate open programs for the Vérité.

### Acknowledgments

The original Rendition engineers designed the Vérité and published the software interfaces on which these SDKs are based. The [Vérité Research Archive](https://github.com/neetburst/verite-research-archive) provides historical and technical context for the hardware.

## 2. Programming Guides

| Document | Scope |
|---|---|
| [OpenSpeedy3D Programming Guide](reports/OpenSpeedy3D-Programming-Guide.pdf) | Watcom OMF builds, DOS presentation, drawing, textures, and FIFO and DMA command lists |
| [OpenRRedline Programming Guide](reports/OpenRRedline-Programming-Guide.pdf) | Win32 import libraries, windowed and fullscreen presentation, rendering, and raw command lists |

Both guides include an index generated from the public headers. Editable text and the guide generator live under [tools/docs](tools/docs). The [compatibility register](compatibility/README.md) records the release baselines, tested behavior, and remaining hardware work.

## 3. Published Reference Documents

See the [reference register](references/README.md) for the historical SDKs, the RRedline programming guide, and the Vérité technical specification. The source and test packages use independent implementations and original test inputs. [Source and distribution record](PROVENANCE.md)

## 4. Building the SDKs

Use PowerShell with a 32-bit DOS Open Watcom toolchain and i686 MinGW-w64.

```powershell
./sdk/build.ps1 -WatcomRoot C:/OpenWatcom -ToolchainBin C:/mingw32/bin -RunWindowsSmoke
```

Use `-Target OpenSpeedy3D` or `-Target OpenRRedline` to build one SDK. OpenSpeedy3D produces `vlib.lib` and `vlibr.lib`. OpenRRedline builds `redline.dll` and `verite.dll` along with their import libraries. See the [tool procedures](tools/README.md) for documentation builds, guest probes, and standalone RVUX.

## 5. Validation Tools

| Facility | Tool group |
|---|---|
| DOS and Win32 SDK builds | [SDK entry points](sdk/README.md) |
| Reference comparisons and pixel oracles | [Evidence index](evidence/README.md) |
| Produced captures and their interpretation | [Measurement register](measurements/README.md) |
| GNU Vérité assembler, linker and open firmware | [RISC toolchain](sdk/risc-toolchain/README.md) |

## 6. Document and Source Notice

The open SDKs and programming guides use the [MIT License](LICENSES/MIT.txt). Historical names identify the interfaces and hardware. Original Rendition code, binaries, manuals, and media are external references. [Provenance](PROVENANCE.md)

```powershell
python tools/verify_archive.py
```
