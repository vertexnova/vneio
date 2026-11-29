# Example 10 — font atlas

- `loadTtfSdfAtlas` rasterizes printable ASCII from a TTF into a single-channel signed distance field and writes it
  as `font_atlas_sdf.png` under `VNEIO_TEST_OUTPUT_DIR`. Use it only for fonts you trust: stb_truetype does no
  range checking of the font's internal offsets.
- `loadMsdfAtlas` reads the JSON + PNG pair that msdf-atlas-gen writes (here a real Noto Sans atlas).
