# Example 08 — volume preview

Loads a 32^3 int16 volume, finds its value range, windows it to 8 bits with `volume_utils`, and writes
`volume_axial.png`, `volume_coronal.png`, `volume_sagittal.png` and `volume_mip.png` (a maximum-intensity
projection) under `VNEIO_TEST_OUTPUT_DIR`. Also shows the Stanford dataset presets and the `.tar` / `.tar.gz`
archive lookup.

Run `bin/examples/08_VolumePreview` and open the PNGs.
