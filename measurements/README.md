# Measurement Register

Run the SDK probes to produce RGB565, Z16, and command-reply captures. Store generated files under the selected output directory. Capture format, expected dimensions, and per-test coverage are described in the [evidence index](../evidence/README.md). Historical reference binaries and guest disk images are separate inputs.

The [FIFO transport matrix](fifo-matrix.csv) records the checks run on the DOS and Windows software SDKs and both standalone RVUX profiles. It records full-frame comparisons with the fixture's expected pixels. It does not record physical-board measurements.
