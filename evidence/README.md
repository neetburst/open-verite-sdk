# Evidence Index

## 1. Raw FIFO and DMA Packets

One original packet fixture covers memory fill and upload, particles, ARGB compositing, QSpan, a centered rectangle, and compressed sprite runs. Each stage checks a 32 by 16 RGB565 plane. The mixed replay sends the same work in a 75-word burst.

| Environment | Transport | Check |
|---|---|---|
| OpenSpeedy3D in FreeDOS | Host-pointer FIFO and registered split-descriptor DMA | All 512 pixels after each stage and the burst |
| OpenRRedline on Windows | Raw command words and split DMA-list payloads | All 512 pixels after each stage and the burst |
| OpenRRedline in Windows 95 OSR2 | Raw command words and split DMA-list payloads | All 512 pixels after each stage and the burst |
| Standalone RVUX V1000 and V2200 | PIO and PCI bus-master DMA | All 512 pixels and surrounding guard bytes after each stage and the burst |

The [surface oracle](../sdk/shared/tests/fifo_pixels.h) defines expected pixels. The two [SDK runners](../sdk/shared/tests/sdk_fifo.c) and the [RVUX runner](../sdk/shared/tests/rvux_fifo.c) submit equivalent packet streams. The historical RVUX comparison uses a caller-supplied reference firmware image. The default SDK checks use original test data without that image.

## 2. Open Firmware

The [native firmware probe](../sdk/risc-toolchain/tests/rvux_firmware.c) checks PIO and DMA on standalone RVUX V1000 and V2200. It compares all 3,072 RGB565 pixels plus guard bytes for each command and a 72-word burst. The open firmware uses its own clear and rectangle protocol.

## 3. Other SDK Checks

The [SDK checks](../sdk/README.md#standalone-rvux-checks) compare point sampling, perspective, Z16, and alpha against standalone RVUX. Platform probes cover DOS VGA mode restoration and Windows display mode restoration. The [compatibility register](../compatibility/README.md) records the historical interface baselines.
