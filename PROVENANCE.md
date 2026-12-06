# Source and Distribution Record

## 1. Programming Guides

The two guides use the original RRedline programming guide as a visual reference for the US Letter page size, cover arrangement, type hierarchy, table of contents, and text column. The example code and narrative describe the open SDKs. The API index is generated from their public headers. The cover imprint uses horizontally scaled Arial for the reference's Arial Narrow. The PDF generator uses a local font installation. Font installers and the original PDF are separate.

## 2. Published Reference Documents

The [reference register](references/README.md) lists the evidence used to identify the public API declarations, binary ordinals, packet layouts, and historical presentation. `REND.7z` is a reference input for research and contains material with its own terms. The SDK build does not depend on it.

## 3. Implementation and Tools

The SDKs contain independent host command queues, software surface management, rasterization, packet decoding, and build scripts. Integration tests supply their own memory and drawing data. The RISC toolchain directory contains the project overlays and original open firmware. Follow its license notices and build instructions when combining it with separately obtained GNU releases. RVUX is an external verification dependency.
