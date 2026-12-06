# Tool Procedures

## 1. SDK Builds

Use [sdk/build.ps1](../sdk/build.ps1) with Open Watcom for DOS and i686 MinGW-w64 for Windows. Run the generated DOS probes in FreeDOS or DOS under a compatible extender. The Windows build's `-RunWindowsSmoke` flag runs the native test executables from the output directory so that they load the generated DLLs.

## 2. Programming Guides

Use Python 3.10 or later with ReportLab installed. On Windows the guide builder reads Arial, Times New Roman, and Courier New from the system font directory. You can point it at another installation with `--font-directory`.

```powershell
python tools/docs/build_guides.py
```

The output goes to [reports](../reports/README.md). Edit the Markdown chapters under `tools/docs` to change the guide text. Public declarations are taken from `sdk` when you build.

## 3. Standalone RVUX

The [SDK instructions](../sdk/README.md#standalone-rvux-checks) describe the external RVUX build needed for pixel comparisons. The [firmware instructions](../sdk/risc-toolchain/firmware/README.md) show how to build and boot the open Vérité firmware and test PIO and DMA through the RVUX board host.

The [FIFO probe build script](../sdk/shared/tests/build-fifo-check.ps1) accepts `-SdkDirectory`, `-OutputDirectory`, `-WatcomRoot`, and `-ToolchainBin`. Run its `FIFOPROB.EXE` in FreeDOS and use `-RunWindows` to execute its Windows probe. Use `-RvuxRoot` and `-ReferenceFirmware` to compare against the optional legacy RVUX oracle. The script's help includes parameter examples.
